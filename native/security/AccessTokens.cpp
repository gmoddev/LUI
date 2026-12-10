#include "AccessTokens.h"
#include "TlsPeer.h"
#include "JwtValidation.h"
#include <algorithm>
#include <openssl/crypto.h>

namespace Lui::Security {
namespace {
using namespace Detail::Jwt;
bool Audience(const Json& Claims, const std::string& Expected) {
    auto Entry=Claims.find("aud"); if(Entry==Claims.end())return false;
    if(Entry->is_string())return *Entry==Expected;
    if(!Entry->is_array() || Entry->empty() || Entry->size()>8)return false;
    std::set<std::string> Seen;
    for(const auto& Item:*Entry) {
        if(!Item.is_string() || !Text(Item.get<std::string>()) || !Seen.insert(Item.get<std::string>()).second)return false;
    }
    return Seen.count(Expected)!=0;
}
bool RequiredText(const Json& Claims, const char* Name, size_t Maximum=512) {
    auto Entry=Claims.find(Name); return Entry!=Claims.end() && Entry->is_string() && Text(Entry->get<std::string>(),Maximum);
}
bool AccessType(const Json& Header) {
    if(!RequiredText(Header,"typ",64))return false;
    auto Value=Header["typ"].get<std::string>();
    for(auto& C:Value)if(C>='A' && C<='Z')C=static_cast<char>(C-'A'+'a');
    return Value=="at+jwt" || Value=="application/at+jwt";
}
}
namespace Detail {
struct AccessTokenState {
    mutable std::mutex Mutex;
    TimeGuard Clock;
    SessionStore Sessions;
    AccessTokenProfile Profile;
    std::map<std::string,jwt::algorithm::rsa> Keys;
    bool Valid=false, Closed=false;
    AccessTokenState(TimeSource& Source, Limits Bounds):Clock(Source,Bounds.ClockDriftMs),Sessions(Source,Bounds) {}
    Status Read(TimeSample& Now) {
        auto Result=Clock.Read(Now);
        if(Result!=Status::Ok)Sessions.Clear();
        return Result;
    }
};
}
AccessTokenOwner::AccessTokenOwner(TimeSource& Source, const AccessTokenProfile& Profile, Limits Bounds)
    :State(std::make_shared<Detail::AccessTokenState>(Source,Bounds)) {
    if(!Text(Profile.Provider) || !Text(Profile.Issuer,2048) || Profile.Issuer.rfind("https://",0)!=0 ||
       Profile.Issuer.find_first_of("?#\r\n\t ")!=std::string::npos || !Text(Profile.Audience) || !Text(Profile.Revision,128) ||
       Profile.ExpiresAtUtcMs<=0 || Profile.ExpiresAtUtcMs>=MaximumDate*1000 || Profile.Keys.empty() || Profile.Keys.size()>8 ||
       !Profile.MaximumTokenAgeSeconds || Profile.MaximumTokenAgeSeconds>3600 ||
       !Profile.MaximumTokenLifetimeSeconds || Profile.MaximumTokenLifetimeSeconds>3600)return;
    try {
        for(const auto& Key:Profile.Keys) {
            if(!Text(Key.Id,128) || State->Keys.count(Key.Id))return;
            auto Public=PublicRsa(Key.PublicPem); if(!Public)return;
            State->Keys.emplace(Key.Id,jwt::algorithm::rsa(std::move(Public),EVP_sha256,"RS256"));
        }
        State->Profile=Profile; State->Valid=true;
    } catch(const std::exception&) { State->Keys.clear(); }
}
AccessTokenOwner::~AccessTokenOwner() { Close(); }
void AccessTokenOwner::Close() {
    std::lock_guard<std::mutex> Lock(State->Mutex); State->Closed=true; State->Sessions.Clear();
}
Statistics AccessTokenOwner::GetStatistics() const {
    std::lock_guard<std::mutex> Lock(State->Mutex);
    auto Value=State->Sessions.GetStatistics();
    Value.ClockFaulted=Value.ClockFaulted || State->Clock.IsFaulted(); return Value;
}
Status AccessTokenOwner::Open(const std::string& AccessToken, const SessionBinding& HostBinding,
    uint64_t LifetimeMs, std::unique_ptr<AccessSession>& Output) {
    return OpenToken(AccessToken,HostBinding,LifetimeMs,Output,{},{});
}
Status AccessTokenOwner::OpenCertificateBound(const std::string& AccessToken, std::shared_ptr<PeerTrust> Trust,
    std::shared_ptr<const TlsPeer> Peer, uint64_t LifetimeMs, std::unique_ptr<AccessSession>& Output) {
    Output.reset();
    if(!Trust || !Peer)return Status::Denied;
    SessionBinding Binding{State->Profile.Audience,Peer->GetCertificateThumbprint(),Peer->GetChannelBinding()};
    return OpenToken(AccessToken,Binding,LifetimeMs,Output,std::move(Trust),std::move(Peer));
}
Status AccessTokenOwner::OpenToken(const std::string& AccessToken, const SessionBinding& HostBinding,
    uint64_t LifetimeMs, std::unique_ptr<AccessSession>& Output, std::shared_ptr<PeerTrust> Trust, std::shared_ptr<const TlsPeer> Peer) {
    Output.reset(); std::lock_guard<std::mutex> Lock(State->Mutex);
    if(!State->Valid)return Status::InvalidInput;
    if(State->Closed)return Status::Denied;
    if(HostBinding.Audience!=State->Profile.Audience || !Text(HostBinding.Device) || !Text(HostBinding.Channel))return Status::Denied;
    if(!TokenShape(AccessToken))return Status::Denied;
    TimeSample Now; auto Result=State->Read(Now); if(Result!=Status::Ok)return Result;
    if(Trust) { Result=Trust->Validate(*Peer); if(Result!=Status::Ok)return Result; }
    if(Now.UtcMs>=State->Profile.ExpiresAtUtcMs)return Status::Denied;
    try {
        const auto Decoded=jwt::decode<StrictTraits>(AccessToken);
        const Json Header=Decoded.get_header_json(), Claims=Decoded.get_payload_json();
        for(const auto& Field:Header.items())if(Field.key()!="alg" && Field.key()!="kid" && Field.key()!="typ")return Status::Denied;
        if(Decoded.get_algorithm()!="RS256" || !RequiredText(Header,"kid",128) || !AccessType(Header))return Status::Denied;
        const auto Key=State->Keys.find(Decoded.get_key_id()); if(Key==State->Keys.end())return Status::Denied;
        int64_t Exp=0, Iat=0, Nbf=0;
        if(!Date(Claims,"exp",Exp) || !Date(Claims,"iat",Iat) || !Date(Claims,"nbf",Nbf,false) ||
           !RequiredText(Claims,"sub",255) || !RequiredText(Claims,"client_id") || !RequiredText(Claims,"jti") ||
           !Audience(Claims,State->Profile.Audience))return Status::Denied;
        if(Peer) {
            if(!Claims.contains("cnf") || !Claims["cnf"].is_object() || Claims["cnf"].size()!=1 ||
               !RequiredText(Claims["cnf"],"x5t#S256",43) || Claims["cnf"]["x5t#S256"]!=Peer->GetCertificateThumbprint())return Status::Denied;
        } else if(Claims.contains("cnf"))return Status::Denied;
        // cnf requires a separately implemented proof-of-possession profile; never
        // silently downgrade it to this signed bearer-token component.
        auto Verifier=jwt::verify<VerificationClock,StrictTraits>({State->Clock,Now});
        Verifier.allow_algorithm(Key->second).with_issuer(State->Profile.Issuer).with_audience(State->Profile.Audience);
        std::error_code Error; Verifier.verify(Decoded,Error); if(Error)return Status::Denied;
        const auto End=std::min({Exp,State->Profile.ExpiresAtUtcMs,
            Iat+static_cast<int64_t>(State->Profile.MaximumTokenAgeSeconds)*1000});
        if(Now.UtcMs>=End || Iat>Now.UtcMs || Exp<=Iat ||
           Exp-Iat>static_cast<int64_t>(State->Profile.MaximumTokenLifetimeSeconds)*1000)return Status::Denied;
        auto Candidate=std::unique_ptr<AccessSession>(new AccessSession(State));
        Candidate->ClientId=Claims["client_id"].get<std::string>();
        Candidate->Trust=std::move(Trust); Candidate->Peer=std::move(Peer);
        Result=State->Sessions.Create({State->Profile.Provider,State->Profile.Issuer,Claims["sub"].get<std::string>(),End},
            HostBinding,LifetimeMs,Candidate->Reference);
        if(Result!=Status::Ok)return Result;
        Candidate->Active=true; Output=std::move(Candidate); return Status::Ok;
    } catch(const ClockFailure&) { State->Sessions.Clear(); return Status::ClockUnavailable; }
      catch(const std::exception&) { return Status::Denied; }
}
AccessSession::~AccessSession() {
    // Failed Open destroys an inactive candidate while the owner mutex is held.
    // As with every C++ object, destruction must not race calls using the object.
    if(Active)Revoke();
    OPENSSL_cleanse(Reference.data(),Reference.size());
}
void AccessSession::Revoke() {
    if(!State)return;
    std::lock_guard<std::mutex> Lock(State->Mutex);
    if(Active) {
        // A provider failure must not strand an unreachable live record.
        if(State->Sessions.Revoke(Reference)!=Status::Ok)State->Sessions.Clear();
        Active=false;
    }
    OPENSSL_cleanse(Reference.data(),Reference.size());
}
Status AccessSession::Validate(const SessionBinding& Expected, AccessSessionSnapshot& Output) {
    Output={}; std::lock_guard<std::mutex> Lock(State->Mutex);
    if(!Active || State->Closed)return Status::Denied;
    TimeSample Now; auto Result=State->Read(Now); if(Result!=Status::Ok)return Result;
    if(Trust) { Result=Trust->Validate(*Peer); if(Result!=Status::Ok)return Result; }
    Result=State->Sessions.Validate(Reference,Expected,Output.Session);
    if(Result==Status::Ok)Output.ClientId=ClientId;
    return Result;
}
}
