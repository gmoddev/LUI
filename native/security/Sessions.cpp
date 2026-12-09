#include "Sessions.h"
#include <algorithm>
#include <limits>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <time.h>
#endif

namespace Lui::Security {
namespace {
bool Text(const std::string& Value, size_t Maximum=512) {
    return !Value.empty() && Value.size()<=Maximum && Value.find('\0')==std::string::npos;
}
bool Valid(const SessionBinding& Value) { return Text(Value.Audience) && Text(Value.Device) && Text(Value.Channel); }
bool Valid(const HandleBinding& Value) { return Text(Value.Purpose) && Text(Value.Resource) && Text(Value.Revision); }
bool Same(const SessionBinding& A, const SessionBinding& B) {
    return A.Audience==B.Audience && A.Device==B.Device && A.Channel==B.Channel;
}
bool Same(const HandleBinding& A, const HandleBinding& B) {
    return A.Purpose==B.Purpose && A.Resource==B.Resource && A.Revision==B.Revision;
}
bool Hash(const Token& Input, Token& Output) {
    size_t Written=0;
    return EVP_Q_digest(nullptr,"SHA256",nullptr,Input.data(),Input.size(),Output.data(),&Written)==1 && Written==Output.size();
}
struct CandidateToken {
    Token Value{};
    ~CandidateToken() { OPENSSL_cleanse(Value.data(),Value.size()); }
};
}

bool ReadSystemTime(TimeSample& Output) noexcept {
    Output={};
#if defined(_WIN32)
    FILETIME Raw{}; GetSystemTimePreciseAsFileTime(&Raw);
    ULARGE_INTEGER Ticks{}; Ticks.LowPart=Raw.dwLowDateTime; Ticks.HighPart=Raw.dwHighDateTime;
    constexpr uint64_t Epoch=116444736000000000ULL;
    if(Ticks.QuadPart<Epoch)return false;
    Output={static_cast<int64_t>((Ticks.QuadPart-Epoch)/10000),GetTickCount64()};
    return true;
#elif defined(__linux__)
    timespec Utc{}, Elapsed{};
    if(clock_gettime(CLOCK_REALTIME,&Utc) || clock_gettime(CLOCK_BOOTTIME,&Elapsed) ||
       Utc.tv_sec<0 || Elapsed.tv_sec<0 || Utc.tv_sec>(std::numeric_limits<int64_t>::max()-999)/1000 ||
       static_cast<uint64_t>(Elapsed.tv_sec)>(std::numeric_limits<uint64_t>::max()-999)/1000)return false;
    Output={static_cast<int64_t>(Utc.tv_sec)*1000+Utc.tv_nsec/1000000,
        static_cast<uint64_t>(Elapsed.tv_sec)*1000+static_cast<uint64_t>(Elapsed.tv_nsec)/1000000};
    return true;
#else
    return false; // No silent fallback to a clock that might exclude suspend.
#endif
}

SessionStore::SessionStore(TimeSource& Source, Limits Bounds):Source(Source),Bounds(Bounds) {
    ValidLimits=Bounds.Sessions>0 && Bounds.Sessions<=4096 && Bounds.Handles>0 && Bounds.Handles<=16384 &&
        Bounds.LifetimeMs>0 && Bounds.LifetimeMs<=86400000 && Bounds.ClockDriftMs<=60000;
}
Status SessionStore::Now(TimeSample& Output) {
    if(ClockFaulted)return Status::ClockUnavailable;
    if(!Source.Read(Output) || Output.UtcMs<=0 ||
       (HasAnchor && (Output.UtcMs<Previous.UtcMs || Output.ElapsedMs<Previous.ElapsedMs))) {
        ClockFaulted=true; Sessions.clear(); Handles.clear(); return Status::ClockUnavailable;
    }
    if(HasAnchor) {
        const auto UtcDelta=static_cast<uint64_t>(Output.UtcMs-Anchor.UtcMs);
        const auto ElapsedDelta=Output.ElapsedMs-Anchor.ElapsedMs;
        const auto Difference=UtcDelta>ElapsedDelta?UtcDelta-ElapsedDelta:ElapsedDelta-UtcDelta;
        if(Difference>Bounds.ClockDriftMs) {
            ClockFaulted=true; Sessions.clear(); Handles.clear(); return Status::ClockUnavailable;
        }
    } else { Anchor=Output; HasAnchor=true; }
    Previous=Output; return Status::Ok;
}
bool SessionStore::Expired(const Deadline& End, const TimeSample& Now) const {
    return Now.UtcMs>=End.UtcMs || Now.ElapsedMs>=End.ElapsedMs;
}
bool SessionStore::End(const TimeSample& Now, uint64_t LifetimeMs, int64_t IdentityExpiry, Deadline& Output) const {
    if(!LifetimeMs || LifetimeMs>Bounds.LifetimeMs || IdentityExpiry<=Now.UtcMs)return false;
    const auto Remaining=std::min(LifetimeMs,static_cast<uint64_t>(IdentityExpiry-Now.UtcMs));
    if(Remaining>std::numeric_limits<uint64_t>::max()-Now.ElapsedMs)return false;
    // Remaining <= IdentityExpiry - Now.UtcMs, so signed addition cannot overflow.
    Output={Now.UtcMs+static_cast<int64_t>(Remaining),Now.ElapsedMs+Remaining}; return true;
}
void SessionStore::Remove(const Token& Digest) {
    Sessions.erase(Digest);
    for(auto Item=Handles.begin();Item!=Handles.end();) {
        if(Item->second.Session==Digest)Item=Handles.erase(Item); else ++Item;
    }
}
void SessionStore::Prune(const TimeSample& Now) {
    for(auto Item=Sessions.begin();Item!=Sessions.end();) {
        if(Expired(Item->second.End,Now)) { const auto Digest=Item->first; ++Item; Remove(Digest); }
        else ++Item;
    }
    for(auto Item=Handles.begin();Item!=Handles.end();) {
        if(Expired(Item->second.End,Now))Item=Handles.erase(Item); else ++Item;
    }
}
Status SessionStore::Allocate(Token& Output, Token& Digest) {
    // Bound collision retries; no weak/predictable fallback on entropy failure.
    for(unsigned Attempt=0;Attempt<4;++Attempt) {
        if(RAND_priv_bytes(Output.data(),static_cast<int>(Output.size()))!=1 || !Hash(Output,Digest)) {
            OPENSSL_cleanse(Output.data(),Output.size()); return Status::CryptoUnavailable;
        }
        if(!Sessions.count(Digest) && !Handles.count(Digest))return Status::Ok;
    }
    OPENSSL_cleanse(Output.data(),Output.size()); return Status::CryptoUnavailable;
}
Status SessionStore::Find(const Token& Session, const SessionBinding& Expected, const TimeSample& Now,
    Token& Digest, SessionRecord*& Output) {
    Output=nullptr;
    if(!Hash(Session,Digest))return Status::CryptoUnavailable;
    auto Item=Sessions.find(Digest);
    if(Item==Sessions.end())return Status::Denied;
    if(Expired(Item->second.End,Now)) { Remove(Digest); return Status::Denied; }
    if(!Same(Expected,Item->second.Value.Binding))return Status::Denied;
    Output=&Item->second; return Status::Ok;
}
Status SessionStore::Create(const Identity& Principal, const SessionBinding& Binding, uint64_t LifetimeMs, Token& Output) {
    Output={}; std::lock_guard<std::mutex> Lock(Mutex);
    if(!ValidLimits || !Text(Principal.Provider) || !Text(Principal.Issuer,2048) || !Text(Principal.Subject) || !Valid(Binding))return Status::InvalidInput;
    TimeSample Time; auto Result=Now(Time); if(Result!=Status::Ok)return Result;
    Deadline EndAt{}; if(!End(Time,LifetimeMs,Principal.ExpiresAtUtcMs,EndAt))return Status::InvalidInput;
    Prune(Time); if(Sessions.size()>=Bounds.Sessions)return Status::Capacity;
    CandidateToken Candidate; Token Digest{}; Result=Allocate(Candidate.Value,Digest); if(Result!=Status::Ok)return Result;
    Sessions.emplace(Digest,SessionRecord{{Principal,Binding,EndAt.UtcMs},EndAt});
    Output=Candidate.Value; return Status::Ok;
}
Status SessionStore::Validate(const Token& Session, const SessionBinding& Expected, Snapshot& Output) {
    Output={}; std::lock_guard<std::mutex> Lock(Mutex);
    if(!ValidLimits || !Valid(Expected))return Status::InvalidInput;
    TimeSample Time; auto Result=Now(Time); if(Result!=Status::Ok)return Result;
    Token Digest{}; SessionRecord* Item=nullptr;
    Result=Find(Session,Expected,Time,Digest,Item); if(Result==Status::Ok)Output=Item->Value; return Result;
}
Status SessionStore::IssueHandle(const Token& Session, const SessionBinding& Expected,
    const HandleBinding& Binding, uint64_t LifetimeMs, Token& Output) {
    Output={}; std::lock_guard<std::mutex> Lock(Mutex);
    if(!ValidLimits || !Valid(Expected) || !Valid(Binding))return Status::InvalidInput;
    TimeSample Time; auto Result=Now(Time); if(Result!=Status::Ok)return Result;
    Prune(Time); Token SessionDigest{}; SessionRecord* Item=nullptr;
    Result=Find(Session,Expected,Time,SessionDigest,Item); if(Result!=Status::Ok)return Result;
    Deadline EndAt{}; if(!End(Time,LifetimeMs,Item->End.UtcMs,EndAt))return Status::InvalidInput;
    EndAt.ElapsedMs=std::min(EndAt.ElapsedMs,Item->End.ElapsedMs);
    if(Handles.size()>=Bounds.Handles)return Status::Capacity;
    CandidateToken Candidate; Token Digest{}; Result=Allocate(Candidate.Value,Digest); if(Result!=Status::Ok)return Result;
    Handles.emplace(Digest,HandleRecord{SessionDigest,Binding,EndAt});
    Output=Candidate.Value; return Status::Ok;
}
Status SessionStore::ResolveHandle(const Token& Handle, const Token& Session, const SessionBinding& Expected,
    const HandleBinding& Binding, Snapshot& Output) {
    Output={}; std::lock_guard<std::mutex> Lock(Mutex);
    if(!ValidLimits || !Valid(Expected) || !Valid(Binding))return Status::InvalidInput;
    TimeSample Time; auto Result=Now(Time); if(Result!=Status::Ok)return Result;
    Token SessionDigest{}, HandleDigest{}; SessionRecord* Item=nullptr;
    Result=Find(Session,Expected,Time,SessionDigest,Item); if(Result!=Status::Ok)return Result;
    if(!Hash(Handle,HandleDigest))return Status::CryptoUnavailable;
    auto Entry=Handles.find(HandleDigest);
    if(Entry==Handles.end())return Status::Denied;
    if(Expired(Entry->second.End,Time)) { Handles.erase(Entry); return Status::Denied; }
    if(Entry->second.Session!=SessionDigest || !Same(Entry->second.Binding,Binding))return Status::Denied;
    Output=Item->Value; Output.ExpiresAtUtcMs=Entry->second.End.UtcMs; return Status::Ok;
}
Status SessionStore::Revoke(const Token& Session) {
    std::lock_guard<std::mutex> Lock(Mutex); Token Digest{};
    if(!Hash(Session,Digest))return Status::CryptoUnavailable;
    Remove(Digest); return Status::Ok;
}
void SessionStore::RevokeIdentity(const std::string& Provider, const std::string& Issuer, const std::string& Subject) {
    std::lock_guard<std::mutex> Lock(Mutex);
    for(auto Item=Sessions.begin();Item!=Sessions.end();) {
        const auto& Principal=Item->second.Value.Principal;
        if(Principal.Provider==Provider && Principal.Issuer==Issuer && Principal.Subject==Subject) {
            const auto Digest=Item->first; ++Item; Remove(Digest);
        } else ++Item;
    }
}
void SessionStore::Clear() {
    std::lock_guard<std::mutex> Lock(Mutex); Sessions.clear(); Handles.clear();
    // A clock fault is terminal for this store; Clear must not restore admission.
}
Statistics SessionStore::GetStatistics() const {
    std::lock_guard<std::mutex> Lock(Mutex); return {Sessions.size(),Handles.size(),ClockFaulted};
}
}
