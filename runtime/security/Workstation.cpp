#include "Workstation.h"
#include "../../native/security/Workstation.h"
#include "../../native/security/AccessTokens.h"
#include "../../native/security/TlsPeer.h"
#include "../../native/security/HostTime.h"
#include "../../native/security/Authority.h"
#include "../../native/security/JwtValidation.h"
#include "../../native/credentials/Resolve.h"
#include "../../native/postgresql/Admission.h"
#include "../internal/State.h"
#include "../internal/NativeServices.h"
#include "../network/tls/Provider.h"
#include "../network/http/Parser.h"
#include "../network/http/Serializer.h"
#include "lua.h"
#include "lualib.h"
#include <asio.hpp>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <map>
#include <thread>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <filesystem>
#include <cstring>
#include <cstdio>

namespace Lui::Workstation {
using namespace Lui::Security;
using Json=nlohmann::json;
struct Owner;
struct Context {
    std::weak_ptr<Owner> OwnerRef;
    std::shared_ptr<Lui::Tls::Stream> Transport;
    std::shared_ptr<const TlsPeer> Peer;
    std::unique_ptr<AccessSession> Session;
    SessionBinding Binding;
    std::string Token,TokenId,RequestId,SessionId;
    LuiNativeIdV2 Handle{};
    bool InitialReference=false,Live=true,Revoked=false;
    uint64_t ProofGeneration=1;
    TimeSample StatusEnd{};
    enum class Outcome { Pending,Withheld,Submitted,Unknown };
    Outcome Result=Outcome::Pending;
    size_t BytesAdmitted=0;
    ~Context() { OPENSSL_cleanse(Token.data(),Token.size()); }
};
struct Output {
    std::shared_ptr<Context> Request;
    std::unique_ptr<OutputLease> Lease;
    uint64_t ProofGeneration=0;
};
struct Resource {
    LuiNativeIdV2 Id{};
    unsigned Kind=0;
    std::shared_ptr<Context> Request;
    std::shared_ptr<Output> OutputValue;
    std::unique_ptr<AuthorityChange> Change;
    std::shared_ptr<void> DatabasePermit;
};
struct Job {
    LuiNativeIdV2 Request{},Handle{};
    std::shared_ptr<Context> Value;
    unsigned Method=0;
    LuiNativeHostV2 Host{};
    bool SessionHeld=false,HandleHeld=false;
    std::atomic<bool> Canceled{false},Completed{false};
    std::function<void(bool)> Callback;
    ~Job() {
        if(HandleHeld)Host.ReleaseHandle(Host.Session,Handle);
        if(SessionHeld)Host.ReleaseSession(Host.Session);
    }
};
struct Owner:std::enable_shared_from_this<Owner> {
    HostTimeSource Time;
    AuthorityGate Gate;
    std::shared_ptr<PeerTrust> Trust;
    std::unique_ptr<AccessTokenOwner> Tokens;
    AccessTokenProfile Profile;
    std::shared_ptr<Lui::Tls::Settings> ControlTls;
    Lui::Http::Url ControlUrl;
    asio::ip::address ControlAddress;
    LuiNativeHostV2 Host{sizeof(LuiNativeHostV2),2};
    std::mutex Mutex;
    std::condition_variable Changed;
    std::map<uint64_t,std::shared_ptr<Resource>> Resources;
    std::map<uint64_t,std::shared_ptr<Job>> Jobs;
    std::deque<std::shared_ptr<Job>> Queue;
    std::thread Worker;
    std::atomic<bool> Closed{false};
    uint64_t Submitted=0,Withheld=0,Unknown=0;
    uint32_t LifetimeMs=30000,FreshnessMs=100,ControlTimeoutMs=2000;
    uint64_t NextInternal=UINT64_MAX;
    std::vector<std::pair<std::string,std::string>> Routes;
    std::string DeviceCrlFile;
    std::weak_ptr<Context> CurrentRequest;
    std::weak_ptr<Resource> CurrentChange;
    std::shared_ptr<void> ActiveDatabasePermit;
    std::shared_ptr<void> AuditServicePermit=std::make_shared<int>(0);
    uint64_t DatabaseTransactions=0;
    bool RequireDatabasePhase=false;
    bool Published=false;
    unsigned ListenPort=0;
    std::string PeerCertificateThumbprint;
    void Run();
    void Stop();
    ~Owner() { Stop(); }
};
namespace {
std::string ReadFile(const std::string& Name,size_t Limit=262144,bool Private=false) {
    struct Descriptor { int Value=-1; ~Descriptor(){if(Value>=0)::close(Value);} } File;
    File.Value=::open(Name.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    struct stat Info{};
    if(File.Value<0 || fstat(File.Value,&Info)!=0 || !S_ISREG(Info.st_mode) || Info.st_size<0 || static_cast<uint64_t>(Info.st_size)>Limit ||
       (Private && (Info.st_uid!=geteuid() || (Info.st_mode&0077))))throw std::runtime_error("InvalidWorkstationProfile");
    std::string Value; std::array<char,4096> Bytes;
    for(;;) {
        const auto Count=::read(File.Value,Bytes.data(),Bytes.size()); if(Count<0)throw std::runtime_error("InvalidWorkstationProfile");
        if(!Count)break; if(Value.size()+static_cast<size_t>(Count)>Limit)throw std::runtime_error("InvalidWorkstationProfile");
        Value.append(Bytes.data(),static_cast<size_t>(Count));
    }
    return Value;
}
std::string Password(const Json& Value) {
    using namespace Lui::Credentials;
    if(!Value.is_object() || Value.size()!=2 || !Value.contains("Kind") || !Value.contains("Reference"))throw std::runtime_error("InvalidWorkstationProfile");
    Kind Source;
    if(Value["Kind"]=="File")Source=Kind::File;
    else if(Value["Kind"]=="Supervisor")Source=Kind::Supervisor;
    else throw std::runtime_error("InvalidWorkstationProfile");
    Secret Result; if(Resolve(Source,Value.at("Reference").get<std::string>(),Result)!=Lui::Credentials::Status::Ok)throw std::runtime_error("InvalidWorkstationProfile");
    return {Result.Data(),Result.Size()};
}
std::string Identifier() {
    unsigned char Bytes[16]; if(RAND_priv_bytes(Bytes,sizeof(Bytes))!=1)throw std::runtime_error("WorkstationUnavailable");
    Bytes[6]=(Bytes[6]&15)|64; Bytes[8]=(Bytes[8]&63)|128; std::string Value;
    const char* Hex="0123456789abcdef";
    for(unsigned Index=0;Index<16;++Index) {
        if(Index==4 || Index==6 || Index==8 || Index==10)Value+='-';
        Value+=Hex[Bytes[Index]>>4]; Value+=Hex[Bytes[Index]&15];
    }
    OPENSSL_cleanse(Bytes,sizeof(Bytes)); return Value;
}
std::string Utc(int64_t Milliseconds) {
    const time_t Seconds=static_cast<time_t>(Milliseconds/1000); tm Value{};
    if(!gmtime_r(&Seconds,&Value))throw std::runtime_error("WorkstationUnavailable");
    char Text[32]; if(!std::strftime(Text,sizeof(Text),"%Y-%m-%dT%H:%M:%SZ",&Value))throw std::runtime_error("WorkstationUnavailable"); return Text;
}
std::shared_ptr<Owner> GetOwner(LuiRuntime* Runtime) {
    return std::static_pointer_cast<Owner>(Runtime->WorkstationOwner);
}
std::shared_ptr<Resource> Find(Owner& Owner,LuiNativeIdV2 Handle,unsigned Kind) {
    std::lock_guard<std::mutex> Lock(Owner.Mutex); auto Entry=Owner.Resources.find(Handle.Value);
    if(Entry==Owner.Resources.end() || Handle.Session!=Entry->second->Id.Session || Entry->second->Kind!=Kind)return {};
    return Entry->second;
}
bool Current(Owner& Owner,Context& Value,AccessSessionSnapshot& Snapshot,TimeSample& Now,bool Source) {
    if(Owner.Closed || !Value.Live || Value.Revoked || !Value.Session || !Owner.Time.Read(Now) ||
       Value.Session->Validate(Value.Binding,Snapshot)!=Lui::Security::Status::Ok)return false;
    return !Source || (Now.UtcMs<Value.StatusEnd.UtcMs && Now.ElapsedMs<Value.StatusEnd.ElapsedMs);
}
// RFC7662 response is obtained directly over captured authenticated TLS, not an
// application callback or workstation-supplied Active/Verified boolean.
bool Introspect(Owner& Owner,const std::shared_ptr<Context>& Value,const std::atomic<bool>* Canceled=nullptr) {
    if(Owner.Closed || (Canceled && *Canceled))return false;
    // Provisioned signed out-of-band device revocation is refreshed on actual
    // intake/release work, never via a workstation field or continuous polling.
    bool DeviceSource=false;
    try {
        auto Crl=ReadFile(Owner.DeviceCrlFile);
        Owner.Gate.Synchronize([&]{DeviceSource=Owner.Trust->ReplaceCrl(Crl)==Lui::Security::Status::Ok;});
    } catch(...) {Owner.Gate.Synchronize([&]{Owner.Trust->ReplaceCrl("");});}
    if(!DeviceSource)return false;
    asio::io_context Io; asio::ip::tcp::socket Socket(Io); asio::steady_timer Timer(Io);
    auto Stream=std::make_shared<Lui::Tls::Stream>(Socket,Owner.ControlTls,false);
    if(!Stream->SetPeerName(Owner.ControlUrl.Host))return false;
    Lui::Http::Message Request; Request.Method="POST"; Request.Target=Owner.ControlUrl.Target;
    Request.Headers={{"content-type","application/x-www-form-urlencoded"}};
    Request.Body="token="+Value->Token+"&token_type_hint=access_token"; Request.KeepAlive=false;
    std::string Wire;
    if(Lui::Http::SerializeRequest(Request,Owner.ControlUrl.Authority,Wire)!=Lui::Http::ErrorCode::None)return false;
    Lui::Http::Limits Bounds; Bounds.BodyBytes=32768;
    Lui::Http::Parser Parser(Lui::Http::MessageKind::Response,Bounds,"POST");
    std::array<char,4096> Buffer{}; bool Done=false,Received=false;
    auto Finish=[&](bool Result) { if(Done)return; Done=true; Received=Result; asio::error_code Error; try{Timer.cancel();}catch(...){} Socket.close(Error); };
    std::function<void()> Read;
    Read=[&] {
        Stream->Socket.async_read_some(asio::buffer(Buffer),[&](const asio::error_code& Error,size_t Count) {
            auto Result=Parser.Feed(std::string_view(Buffer.data(),Count),bool(Error));
            if(Result.Status==Lui::Http::ParseStatus::Complete) { Finish(Result.Consumed==Count); return; }
            if(Error || Result.Status==Lui::Http::ParseStatus::Failed)Finish(false); else Read();
        });
    };
    Timer.expires_after(std::chrono::milliseconds(Owner.ControlTimeoutMs)); Timer.async_wait([&](const asio::error_code& Error){if(!Error)Finish(false);});
    Socket.async_connect({Owner.ControlAddress,Owner.ControlUrl.Port},[&](const asio::error_code& Error) {
        if(Error){Finish(false);return;}
        Stream->Socket.async_handshake(asio::ssl::stream_base::client,[&](const asio::error_code& Error) {
            if(Error){Finish(false);return;}
            asio::async_write(Stream->Socket,asio::buffer(Wire),[&](const asio::error_code& Error,size_t){if(Error)Finish(false);else Read();});
        });
    });
    while(!Done && !Owner.Closed && !(Canceled && *Canceled)) { Io.run_for(std::chrono::milliseconds(10)); Io.restart(); }
    if(!Done)Finish(false); Io.poll();
    OPENSSL_cleanse(Wire.data(),Wire.size()); OPENSSL_cleanse(Request.Body.data(),Request.Body.size());
    const auto* Reply=Parser.GetResult();
    if(!Received || !Reply || Reply->StatusCode!=200)return false;
    try {
        Json Claims; if(!Lui::Security::Detail::Jwt::StrictTraits::parse(Claims,Reply->Body) || !Claims.contains("active") || !Claims["active"].is_boolean())return false;
        if(Claims["active"]!=true) {
            Owner.Gate.Synchronize([&]{Value->Revoked=true;Value->StatusEnd={};++Value->ProofGeneration;}); return false;
        }
        AccessSessionSnapshot Identity; TimeSample Now;
        bool Valid=false; Owner.Gate.Synchronize([&]{Valid=Current(Owner,*Value,Identity,Now,false);});
        if(!Valid)return false;
        const auto& Principal=Identity.Session.Principal;
        if(Claims.value("iss",std::string{})!=Principal.Issuer || Claims.value("sub",std::string{})!=Principal.Subject ||
           Claims.value("client_id",std::string{})!=Identity.ClientId || Claims.value("jti",std::string{})!=Value->TokenId ||
           Claims.at("cnf").at("x5t#S256")!=Value->Peer->GetCertificateThumbprint())return false;
        bool Audience=false;
        if(Claims.at("aud").is_string())Audience=Claims["aud"]==Owner.Profile.Audience;
        else if(Claims["aud"].is_array() && Claims["aud"].size()<=8)
            for(const auto& Entry:Claims["aud"])if(Entry==Owner.Profile.Audience)Audience=true;
        int64_t Exp=0;
        if(!Audience || !Lui::Security::Detail::Jwt::Date(Claims,"exp",Exp) || Now.UtcMs>=Exp)return false;
        Owner.Gate.Synchronize([&] {
            Valid=Current(Owner,*Value,Identity,Now,false); if(!Valid)return;
            Value->StatusEnd={std::min(Exp,Now.UtcMs+Owner.FreshnessMs),Now.ElapsedMs+Owner.FreshnessMs};
        });
        return Valid;
    } catch(const std::exception&) { return false; }
}
void Invalidate(Owner& Owner,const std::shared_ptr<Context>& Value) {
    Owner.Gate.Synchronize([&] { Value->StatusEnd={}; ++Value->ProofGeneration; });
}
Json Describe(Owner& Owner,const std::shared_ptr<Context>& Value) {
    Json Result; Owner.Gate.Synchronize([&] {
        AccessSessionSnapshot Snapshot; TimeSample Now;
        if(!Current(Owner,*Value,Snapshot,Now,true))return;
        Result={{"ProviderInstanceId",Snapshot.Session.Principal.Provider},{"Issuer",Snapshot.Session.Principal.Issuer},
            {"Subject",Snapshot.Session.Principal.Subject},{"ClientId",Snapshot.ClientId},{"SessionId",Value->SessionId},
            {"RequestId",Value->RequestId},{"CommandId",Value->RequestId},{"UtcNow",Utc(Now.UtcMs)},
            {"UtcMilliseconds",Now.UtcMs},{"ExpiresAtUtcMilliseconds",Snapshot.Session.ExpiresAtUtcMs}};
    }); return Result;
}
void Complete(Owner& Owner,LuiNativeIdV2 Request,uint32_t Status,const Json& Value={},LuiNativeIdV2 Handle={}) {
    LuiNativeIdV2 Bytes{};
    if(!Status && !Value.is_null()) {
        const auto Text=Value.dump(); Status=Owner.Host.CopyBytes(Owner.Host.Session,Request,Text.data(),Text.size(),&Bytes);
    }
    Owner.Host.Complete(Owner.Host.Session,Request,Status,Bytes,Status?LuiNativeIdV2{}:Handle);
    if(Bytes.Value)Owner.Host.ReleaseBytes(Owner.Host.Session,Bytes);
    if(Handle.Value)Owner.Host.ReleaseHandle(Owner.Host.Session,Handle);
}
void CompleteJob(Owner& Owner,const std::shared_ptr<Job>& Item,uint32_t Status,const Json& Value={},LuiNativeIdV2 Handle={}) {
    if(Item->Completed.exchange(true)) { if(Handle.Value)Owner.Host.ReleaseHandle(Owner.Host.Session,Handle); return; }
    if(Item->Callback) { Item->Callback(Status==0); return; }
    Complete(Owner,Item->Request,Status,Value,Handle);
}
uint32_t RegisterResource(Owner& Owner,const std::shared_ptr<Resource>& Value,LuiNativeIdV2& Id) {
    const auto Status=Owner.Host.CreateHandle(Owner.Host.Session,Value->Kind,&Id); if(Status)return Status;
    Value->Id=Id;
    try { std::lock_guard<std::mutex> Lock(Owner.Mutex); Owner.Resources.emplace(Id.Value,Value); }
    catch(...) { Owner.Host.ReleaseHandle(Owner.Host.Session,Id); Id={}; return LUI_NATIVE_LIMIT_EXCEEDED; }
    return 0;
}
Json ReleaseDescription(Context& Value) {
    const char* Result=Value.Result==Context::Outcome::Submitted?"Submitted":Value.Result==Context::Outcome::Unknown?"Unknown":"Withheld";
    return {{"Outcome",Result},{"BytesAdmitted",Value.BytesAdmitted},{"RequestId",Value.RequestId}};
}
void NotifyRelease(Owner& Owner,const std::shared_ptr<Context>& Value) {
    std::vector<std::shared_ptr<Job>> Observers;
    {
        std::lock_guard<std::mutex> Lock(Owner.Mutex);
        for(auto Iterator=Owner.Jobs.begin();Iterator!=Owner.Jobs.end();) {
            if(Iterator->second->Method==5 && Iterator->second->Value==Value) {
                Observers.push_back(Iterator->second); Iterator=Owner.Jobs.erase(Iterator);
            } else ++Iterator;
        }
    }
    Json Description; Owner.Gate.Synchronize([&]{Description=ReleaseDescription(*Value);});
    for(const auto& Item:Observers)CompleteJob(Owner,Item,Item->Canceled?LUI_NATIVE_CANCELED:0,Description);
}
void LUI_CALL Start(void* Box,LuiNativeIdV2 Request,uint32_t Method,LuiNativeIdV2 Input,LuiNativeIdV2 Handle) {
    auto Owner=*static_cast<std::shared_ptr<struct Owner>*>(Box);
    try {
        const void* Bytes=nullptr; uint64_t Size=0;
        if(Owner->Closed || Owner->Host.ViewBytes(Owner->Host.Session,Input,&Bytes,&Size) || Size!=2 || std::memcmp(Bytes,"{}",2)) {
            Complete(*Owner,Request,LUI_NATIVE_INVALID_ARGUMENT); return;
        }
        if(Method==2) {
            auto Value=std::make_shared<Resource>(); Value->Kind=3;
            Owner->Gate.Synchronize([&]{Value->Request=Owner->CurrentRequest.lock();});
            if(!Value->Request) {Complete(*Owner,Request,LUI_NATIVE_CAPABILITY_DENIED);return;}
            const auto Result=Owner->Gate.BeginChange(Value->Change); LuiNativeIdV2 Id{};
            const auto Code=Result==Lui::Security::Status::Ok?RegisterResource(*Owner,Value,Id):LUI_NATIVE_WOULD_BLOCK;
            if(!Code)Owner->Gate.Synchronize([&]{Value->DatabasePermit=std::make_shared<int>(0);Owner->ActiveDatabasePermit=Value->DatabasePermit;Owner->CurrentChange=Value;});
            Complete(*Owner,Request,Code,{},Id); return;
        }
        if(Method==3) {
            auto Value=Find(*Owner,Handle,3);
            bool Quiescent=false;
            Owner->Gate.Synchronize([&] {
                Quiescent=Value && !Owner->DatabaseTransactions && Owner->AuditServicePermit.use_count()==1 && Value->DatabasePermit==Owner->ActiveDatabasePermit && Owner->ActiveDatabasePermit.use_count()==2;
                if(Quiescent)Owner->ActiveDatabasePermit.reset();
            });
            auto Code=!Quiescent?LUI_NATIVE_WOULD_BLOCK:Value && Value->Change && Owner->Gate.CompleteChange(*Value->Change)==Lui::Security::Status::Ok?0u:LUI_NATIVE_CLOSED;
            Complete(*Owner,Request,Code,Json{{"Resolved",Code==0}}); return;
        }
        if(Method==4) {
            Json Value;
            {std::lock_guard<std::mutex> Lock(Owner->Mutex); Value={{"Resources",Owner->Resources.size()},{"Pending",Owner->Jobs.size()}};}
            Owner->Gate.Synchronize([&]{Value["Submitted"]=Owner->Submitted;Value["Withheld"]=Owner->Withheld;Value["Unknown"]=Owner->Unknown;Value["DatabaseTransactions"]=Owner->DatabaseTransactions;});
            Complete(*Owner,Request,0,Value); return;
        }
        auto Resource=Find(*Owner,Handle,1);
        if(!Resource || !Resource->Request) { Complete(*Owner,Request,LUI_NATIVE_CLOSED); return; }
        auto Item=std::make_shared<Job>(); Item->Request=Request; Item->Handle=Handle; Item->Value=Resource->Request; Item->Method=Method; Item->Host=Owner->Host;
        auto Status=Owner->Host.RetainSession(Owner->Host.Session); Item->SessionHeld=!Status;
        if(!Status) { Status=Owner->Host.RetainHandle(Owner->Host.Session,Handle); Item->HandleHeld=!Status; }
        if(Status) { Complete(*Owner,Request,Status); return; }
        {
            std::lock_guard<std::mutex> Lock(Owner->Mutex);
            if(Owner->Jobs.size()>=16)Status=LUI_NATIVE_WOULD_BLOCK;
            else { Owner->Jobs.emplace(Request.Value,Item); if(Method!=5)Owner->Queue.push_back(Item); }
        }
        if(Status) { Complete(*Owner,Request,Status); return; }
        if(Method==5) {
            bool Ready=false; Owner->Gate.Synchronize([&]{Ready=Item->Value->Result!=Context::Outcome::Pending;});
            if(Ready)NotifyRelease(*Owner,Item->Value);
        } else Owner->Changed.notify_one();
    } catch(...) { Complete(*Owner,Request,LUI_NATIVE_PROVIDER_FAILURE); }
}
void LUI_CALL Cancel(void* Box,LuiNativeIdV2 Request) {
    auto Owner=*static_cast<std::shared_ptr<struct Owner>*>(Box); std::shared_ptr<Job> Item;
    { std::lock_guard<std::mutex> Lock(Owner->Mutex); auto Found=Owner->Jobs.find(Request.Value); if(Found!=Owner->Jobs.end())Item=Found->second; }
    if(Item) { Item->Canceled=true; Retire(Item->Value); }
}
void LUI_CALL CloseHandle(void* Box,LuiNativeIdV2 Handle,uint32_t) {
    auto Owner=*static_cast<std::shared_ptr<struct Owner>*>(Box); std::shared_ptr<Resource> Value;
    { std::lock_guard<std::mutex> Lock(Owner->Mutex); auto Entry=Owner->Resources.find(Handle.Value); if(Entry!=Owner->Resources.end()){Value=std::move(Entry->second);Owner->Resources.erase(Entry);} }
    if(Value && Value->Kind==1)Retire(Value->Request);
}
void LUI_CALL Shutdown(void* Box) { (*static_cast<std::shared_ptr<struct Owner>*>(Box))->Stop(); }
uint32_t LUI_CALL Poll(void*) { return 1; }
void LUI_CALL Destroy(void* Box) { delete static_cast<std::shared_ptr<struct Owner>*>(Box); }
const LuiNativeMethodV2 Methods[]={
    {sizeof(LuiNativeMethodV2),2,"Inspect",2,4096,1,0,10000,0},
    {sizeof(LuiNativeMethodV2),2,"CaptureOutput",2,4096,1,2,10000,0},
    {sizeof(LuiNativeMethodV2),2,"BeginAuthorityChange",2,4096,0,3,10000,0},
    {sizeof(LuiNativeMethodV2),2,"CompleteAuthorityChange",2,4096,3,0,10000,0},
    {sizeof(LuiNativeMethodV2),2,"Stats",2,4096,0,0,10000,0},
    {sizeof(LuiNativeMethodV2),2,"ObserveRelease",2,4096,1,0,60000,0}
};
}
void Owner::Run() {
    for(;;) {
        std::shared_ptr<Job> Item;
        { std::unique_lock<std::mutex> Lock(Mutex); Changed.wait(Lock,[&]{return Closed || !Queue.empty();}); if(Closed)break; Item=Queue.front();Queue.pop_front(); }
        uint32_t Code=0; Json Result; LuiNativeIdV2 Returned{};
        try {
            if(Item->Canceled)Code=LUI_NATIVE_CANCELED;
            else if(!Introspect(*this,Item->Value,&Item->Canceled)) { std::fputs("[LUI:Workstation] RevocationSourceUnavailableOrDenied\n",stderr); Invalidate(*this,Item->Value); Code=LUI_NATIVE_CAPABILITY_DENIED; }
            else {
                Result=Describe(*this,Item->Value);
                if(Result.is_null()){std::fputs("[LUI:Workstation] ContextUnavailable\n",stderr);Code=LUI_NATIVE_CAPABILITY_DENIED;}
                else if(Item->Method==1) {
                    auto Value=std::make_shared<Resource>(); Value->Kind=2; Value->OutputValue=std::make_shared<struct Output>(); Value->OutputValue->Request=Item->Value;
                    Gate.Synchronize([&]{Value->OutputValue->ProofGeneration=Item->Value->ProofGeneration;});
                    std::shared_ptr<Resource> Change;Gate.Synchronize([&]{Change=CurrentChange.lock();});
                    const auto Captured=Change && Change->Request==Item->Value && Change->Change?
                        Gate.CaptureForChange(*Change->Change,Value->OutputValue->Lease):RequireDatabasePhase?Status::Denied:Gate.Capture(Value->OutputValue->Lease);
                    if(Captured!=Status::Ok)Code=LUI_NATIVE_CAPABILITY_DENIED;
                    else Code=RegisterResource(*this,Value,Returned);
                }
            }
        } catch(...) {Code=LUI_NATIVE_PROVIDER_FAILURE;Invalidate(*this,Item->Value);}
        if(Item->Canceled)Code=LUI_NATIVE_CANCELED;
        CompleteJob(*this,Item,Code,Result,Returned);
        {std::lock_guard<std::mutex> Lock(Mutex); Jobs.erase(Item->Request.Value);}
    }
}
void Owner::Stop() {
    Closed=true; Gate.Close(); Changed.notify_all(); if(Worker.joinable())Worker.join();
    std::map<uint64_t,std::shared_ptr<Job>> Pending;
    {std::lock_guard<std::mutex> Lock(Mutex); Pending.swap(Jobs);Queue.clear();}
    for(const auto& Entry:Pending)CompleteJob(*this,Entry.second,LUI_NATIVE_CANCELED);
}
std::shared_ptr<Context> Capture(LuiRuntime* Runtime,std::shared_ptr<Lui::Tls::Stream> Transport,const Lui::Http::Message& Request) {
    auto Owner=GetOwner(Runtime); if(!Owner || Owner->Closed || !Transport)return {};
    std::string Token;
    for(const auto& Header:Request.Headers)if(Header.Name=="authorization") {
        if(!Token.empty() || Header.Value.size()<8 || Header.Value.size()>32775)return {};
        auto Prefix=Header.Value.substr(0,7); for(auto& C:Prefix)if(C>='A' && C<='Z')C=static_cast<char>(C-'A'+'a');
        if(Prefix!="bearer ")return {}; Token=Header.Value.substr(7);
    }
    if(Token.empty())return {};
    std::unique_ptr<TlsPeer> Peer;
    if(Owner->Trust->Capture(Transport->Socket.native_handle(),Peer)!=Status::Ok){std::fputs("[LUI:Workstation] PeerRejected\n",stderr);return {};}
    if(Owner->Published && Peer->GetCertificateThumbprint()!=Owner->PeerCertificateThumbprint){std::fputs("[LUI:Workstation] PeerRejected\n",stderr);return {};}
    auto Value=std::make_shared<Context>(); Value->OwnerRef=Owner; Value->Transport=std::move(Transport); Value->Peer=std::move(Peer);
    if(Owner->Tokens->OpenCertificateBound(Token,Owner->Trust,Value->Peer,Owner->LifetimeMs,Value->Session)!=Status::Ok){std::fputs("[LUI:Workstation] AccessTokenRejected\n",stderr);return {};}
    Value->Binding={Owner->Profile.Audience,Value->Peer->GetCertificateThumbprint(),Value->Peer->GetChannelBinding()};
    Value->Token=std::move(Token); Value->RequestId=Identifier(); Value->SessionId=Identifier();
    const auto Decoded=jwt::decode<Lui::Security::Detail::Jwt::StrictTraits>(Value->Token);
    Value->TokenId=Decoded.get_payload_json().at("jti").get<std::string>();
    Owner->Gate.Synchronize([&]{Owner->CurrentRequest=Value;});return Value;
}
void PushContext(lua_State* State,const std::shared_ptr<Context>& Value) {
    auto Owner=Value->OwnerRef.lock(); if(!Owner || Owner->Closed)luaL_error(State,"[LUI:Workstation] Closed");
    uint32_t Code=0;
    Owner->Gate.Synchronize([&] {
        if(!Value->Live){Code=LUI_NATIVE_CLOSED;return;}
        if(!Value->Handle.Value) {
            auto Resource=std::make_shared<struct Resource>();Resource->Kind=1;Resource->Request=Value;
            Code=RegisterResource(*Owner,Resource,Value->Handle);if(!Code)Value->InitialReference=true;
        }
    });
    if(Code)luaL_error(State,"[LUI:Workstation] ContextUnavailable");
    PushNativeHandle(State,Owner->Host,Value->Handle);
}
std::shared_ptr<Output> GetOutput(lua_State* State,int Index,const std::shared_ptr<Context>& Value) {
    auto Owner=Value->OwnerRef.lock(); LuiNativeIdV2 Id{};
    if(!Owner || !ReadNativeHandle(State,Index,Owner->Host,Id))return {};
    auto Entry=Find(*Owner,Id,2);
    return Entry && Entry->OutputValue && Entry->OutputValue->Request==Value?Entry->OutputValue:std::shared_ptr<Output>{};
}
void Refresh(const std::shared_ptr<Context>& Value,std::function<void(bool)> Callback) {
    auto Owner=Value->OwnerRef.lock(); if(!Owner || Owner->Closed) {Callback(false);return;}
    auto Item=std::make_shared<Job>(); Item->Value=Value; Item->Method=100; Item->Host=Owner->Host; Item->Callback=std::move(Callback); Item->Handle=Value->Handle;
    auto Code=Owner->Host.RetainSession(Owner->Host.Session); Item->SessionHeld=!Code;
    if(!Code){Code=Owner->Host.RetainHandle(Owner->Host.Session,Item->Handle);Item->HandleHeld=!Code;}
    {
        std::lock_guard<std::mutex> Lock(Owner->Mutex);
        if(Owner->Jobs.size()>=16 || Owner->Closed)Code=LUI_NATIVE_WOULD_BLOCK;
        if(!Code) {Item->Request.Value=Owner->NextInternal--;Owner->Jobs.emplace(Item->Request.Value,Item);Owner->Queue.push_back(Item);}
    }
    if(Code)CompleteJob(*Owner,Item,Code);else Owner->Changed.notify_one();
}
bool Admit(const std::shared_ptr<Context>& Value,const std::shared_ptr<Output>& Output,const std::function<void(size_t&,bool&,const std::function<bool()>&)>& Writer) {
    auto Owner=Value->OwnerRef.lock(); if(!Owner || !Output || Output->Request!=Value || !Output->Lease)return false;
    bool Submitted=false;
    const auto Code=Owner->Gate.Admit(*Output->Lease,[&] {
        AccessSessionSnapshot Snapshot; TimeSample Now;
        if(Owner->DatabaseTransactions || Owner->AuditServicePermit.use_count()!=1 || Output->ProofGeneration!=Value->ProofGeneration || !Current(*Owner,*Value,Snapshot,Now,true))return;
        bool Unknown=true; size_t Admitted=0;
        const auto Fresh=[&]{AccessSessionSnapshot CurrentSnapshot;TimeSample CurrentTime;return Current(*Owner,*Value,CurrentSnapshot,CurrentTime,true);};
        try { Writer(Admitted,Unknown,Fresh); } catch(...) {Unknown=true;}
        Value->BytesAdmitted=Admitted;
        Value->Result=Unknown?Context::Outcome::Unknown:Context::Outcome::Submitted;
        Submitted=!Unknown;
    });
    Owner->Gate.Synchronize([&] {
        if(Code!=Status::Ok || Value->Result==Context::Outcome::Pending)Value->Result=Context::Outcome::Withheld;
        if(Value->Result==Context::Outcome::Submitted)++Owner->Submitted;
        else if(Value->Result==Context::Outcome::Unknown)++Owner->Unknown; else ++Owner->Withheld;
    });
    NotifyRelease(*Owner,Value); return Submitted;
}
void Retire(const std::shared_ptr<Context>& Value) {
    if(!Value)return; auto Owner=Value->OwnerRef.lock(); if(!Owner)return;
    bool Release=false;
    Owner->Gate.Synchronize([&] {
        Value->Live=false; Value->StatusEnd={};
        if(Value->Result==Context::Outcome::Pending) {Value->Result=Context::Outcome::Withheld;++Owner->Withheld;}
        if(Value->Session)Value->Session->Revoke();
        Release=Value->InitialReference; Value->InitialReference=false;
    });
    if(Release) {Lui_CloseNativeHandleV2(Owner->Host.Session,Value->Handle);Owner->Host.ReleaseHandle(Owner->Host.Session,Value->Handle);}
    NotifyRelease(*Owner,Value);
}
void Stop(LuiRuntime* Runtime) { if(auto Owner=GetOwner(Runtime))Owner->Stop(); }
std::shared_ptr<Lui::PostgreSQL::RequestAdmission> DatabaseAdmission(LuiRuntime* Runtime) {
    auto Owner=GetOwner(Runtime); if(!Owner)return {};
    Owner->RequireDatabasePhase=true;
    std::weak_ptr<struct Owner> Weak=Owner;
    auto Result=std::make_shared<Lui::PostgreSQL::RequestAdmission>();
    if(Owner->Published)Result->ValidateAddress=[](const std::string& Address){asio::error_code Error;auto Value=asio::ip::make_address(Address,Error);return !Error && Value.is_loopback();};
    Result->Capture=[Weak]() ->std::shared_ptr<void> {
        auto Owner=Weak.lock(); if(!Owner || Owner->Closed)return {};
        std::shared_ptr<void> Permit;
        Owner->Gate.Synchronize([&] {
            auto Change=Owner->CurrentChange.lock();auto Request=Owner->CurrentRequest.lock();
            if(Change && Request && Change->Request==Request && Request->Live && !Request->Revoked)Permit=Owner->ActiveDatabasePermit;
        });return Permit;
    };
    Result->Check=[Weak](const std::shared_ptr<void>& Permit,const std::atomic<bool>& Canceled,bool Fresh) {
        auto Owner=Weak.lock();if(!Owner || Owner->Closed || Canceled)return false;
        std::shared_ptr<Context> Request;bool Valid=false;
        Owner->Gate.Synchronize([&] {
            auto Change=Owner->CurrentChange.lock();
            if(Change && Permit==Owner->ActiveDatabasePermit && Change->Request==Owner->CurrentRequest.lock()) {
                Request=Change->Request;AccessSessionSnapshot Snapshot;TimeSample Now;Valid=Current(*Owner,*Request,Snapshot,Now,true);
            }
        });
        if(!Request)return false;
        if(Fresh || !Valid) {
            if(!Introspect(*Owner,Request,&Canceled)){Invalidate(*Owner,Request);return false;}
        }
        Owner->Gate.Synchronize([&]{AccessSessionSnapshot Snapshot;TimeSample Now;Valid=Permit==Owner->ActiveDatabasePermit && Current(*Owner,*Request,Snapshot,Now,true);});
        return Valid && !Canceled;
    };
    Result->Admit=[Weak](const std::shared_ptr<void>& Permit,const std::function<int()>& Effect,int& Value) {
        auto Owner=Weak.lock();if(!Owner || Owner->Closed)return false;
        bool Admitted=false;Owner->Gate.Synchronize([&] {
            auto Change=Owner->CurrentChange.lock();AccessSessionSnapshot Snapshot;TimeSample Now;
            if(Change && Permit==Owner->ActiveDatabasePermit && Change->Request==Owner->CurrentRequest.lock() && Current(*Owner,*Change->Request,Snapshot,Now,true)) {
                Value=Effect();Admitted=true;
            }
        });return Admitted;
    };
    Result->Transaction=[Weak](const std::shared_ptr<void>&,bool Open) {
        if(auto Owner=Weak.lock())Owner->Gate.Synchronize([&]{if(Open)++Owner->DatabaseTransactions;else if(Owner->DatabaseTransactions)--Owner->DatabaseTransactions;});
    };
    return Result;
}
std::shared_ptr<Lui::PostgreSQL::RequestAdmission> ServiceDatabaseAdmission(LuiRuntime* Runtime) {
    auto Owner=GetOwner(Runtime);if(!Owner)return {};
    std::weak_ptr<struct Owner> Weak=Owner;auto Result=std::make_shared<Lui::PostgreSQL::RequestAdmission>();
    if(Owner->Published)Result->ValidateAddress=[](const std::string& Address){asio::error_code Error;auto Value=asio::ip::make_address(Address,Error);return !Error && Value.is_loopback();};
    // Explicit separately provisioned service/audit identity, not a missing-user
    // fallback. Database least privilege is qualified by the application owner.
    Result->Capture=[Weak]() ->std::shared_ptr<void> {
        auto Owner=Weak.lock();if(!Owner || Owner->Closed)return {};
        std::shared_ptr<void> Permit;Owner->Gate.Synchronize([&]{if(!Owner->Closed)Permit=Owner->AuditServicePermit;});return Permit;
    };
    Result->Check=[Weak](const std::shared_ptr<void>& Permit,const std::atomic<bool>& Canceled,bool) {
        auto Owner=Weak.lock();return Owner && !Owner->Closed && !Canceled && Permit==Owner->AuditServicePermit;
    };
    Result->Admit=[Weak](const std::shared_ptr<void>& Permit,const std::function<int()>& Effect,int& Value) {
        auto Owner=Weak.lock();if(!Owner || Owner->Closed)return false;
        bool Admitted=false;Owner->Gate.Synchronize([&]{if(!Owner->Closed && Permit==Owner->AuditServicePermit){Value=Effect();Admitted=true;}});return Admitted;
    };
    Result->Transaction=[Weak](const std::shared_ptr<void>&,bool Open) {
        if(auto Owner=Weak.lock())Owner->Gate.Synchronize([&]{if(Open)++Owner->DatabaseTransactions;else if(Owner->DatabaseTransactions)--Owner->DatabaseTransactions;});
    };
    return Result;
}
bool AllowRoute(LuiRuntime* Runtime,const std::string& Method,const std::string& Path) {
    auto Owner=GetOwner(Runtime); return !Owner || std::find(Owner->Routes.begin(),Owner->Routes.end(),std::make_pair(Method,Path))!=Owner->Routes.end();
}
bool AllowListener(LuiRuntime* Runtime,const std::string& Address,const std::string& Family,unsigned Port) {
    auto Owner=GetOwner(Runtime);return !Owner || !Owner->Published || (Address=="0.0.0.0" && Family=="IPv4" && Port==Owner->ListenPort &&
        Runtime->VmLimitBytes && Runtime->VmLimitBytes<=64ull*1024*1024 && Runtime->MaxInterrupts && Runtime->MaxInterrupts<=100000000);
}
void Install(LuiRuntime* Runtime,const std::string& ProfileFile) {
    if(!Runtime || Runtime->ApplicationStarted || Runtime->Network || Runtime->WorkstationOwner)throw std::runtime_error("WorkstationUnavailable");
    if(Runtime->GrantedCapabilities&~(LUI_CAPABILITY_HOST_SERVICES|LUI_CAPABILITY_NETWORK_SERVER))throw std::runtime_error("InvalidWorkstationProfile");
    auto Owner=std::make_shared<struct Owner>(); Json Config;
    if(!Lui::Security::Detail::Jwt::StrictTraits::parse(Config,ReadFile(ProfileFile,65536,true)) || Config.at("SchemaVersion")!=1)throw std::runtime_error("InvalidWorkstationProfile");
    Owner->Published=Config.at("Profile")=="SyntheticPublishedSingleWriterLinuxV1";
    if(!Owner->Published && Config.at("Profile")!="SyntheticSingleWriterLinuxV1")throw std::runtime_error("InvalidWorkstationProfile");
    if(!Owner->Published && !(Runtime->NetworkPolicyFlags&LUI_NETWORK_POLICY_SERVER_LOOPBACK_ONLY))throw std::runtime_error("InvalidWorkstationProfile");
    if(Owner->Published) {
        if(Runtime->NetworkPolicyFlags!=LUI_NETWORK_POLICY_CLIENT_LOOPBACK_ONLY || !Runtime->ServerPortMin || Runtime->ServerPortMin!=Runtime->ServerPortMax)throw std::runtime_error("InvalidWorkstationProfile");
        Owner->ListenPort=Runtime->ServerPortMin;
        Owner->PeerCertificateThumbprint=Config.at("PeerCertificateThumbprint").get<std::string>();
        if(Owner->PeerCertificateThumbprint.size()!=43 || !std::all_of(Owner->PeerCertificateThumbprint.begin(),Owner->PeerCertificateThumbprint.end(),[](unsigned char C){return (C>='a'&&C<='z') || (C>='A'&&C<='Z') || (C>='0'&&C<='9') || C=='-' || C=='_';}))throw std::runtime_error("InvalidWorkstationProfile");
    }
    Owner->Profile.Provider=Config.at("ProviderInstanceId").get<std::string>(); Owner->Profile.Issuer=Config.at("Issuer").get<std::string>();
    Owner->Profile.Audience=Config.at("Audience").get<std::string>(); Owner->Profile.Revision=Config.at("TrustRevision").get<std::string>();
    Owner->Profile.ExpiresAtUtcMs=Config.at("ExpiresAtUtcMilliseconds").get<int64_t>();
    for(const auto& Key:Config.at("SigningKeys"))Owner->Profile.Keys.push_back({Key.at("Id").get<std::string>(),ReadFile(Key.at("PublicKeyFile").get<std::string>(),16384)});
    for(const auto& Route:Config.at("Routes"))Owner->Routes.emplace_back(Route.at("Method").get<std::string>(),Route.at("Path").get<std::string>());
    if(Owner->Routes.empty() || Owner->Routes.size()>8)throw std::runtime_error("InvalidWorkstationProfile");
    if(Owner->Published) {
        auto Routes=Owner->Routes;std::sort(Routes.begin(),Routes.end());
        std::vector<std::pair<std::string,std::string>> Expected{{"GET","/entries"},{"GET","/operation"},{"GET","/receipt"},{"POST","/note"}};
        if(Routes!=Expected)throw std::runtime_error("InvalidWorkstationProfile");
    }
    auto Roots=ReadFile(Config.at("DeviceCaFile").get<std::string>());
    Owner->DeviceCrlFile=Config.at("DeviceCrlFile").get<std::string>();
    Owner->Trust=std::make_shared<PeerTrust>(Owner->Time,Roots,ReadFile(Owner->DeviceCrlFile));
    std::string Error; auto Credential=ReadFile(Config.at("ServerPkcs12File").get<std::string>(),262144,true); auto Secret=Password(Config.at("ServerPassword"));
    auto Tls=Lui::Tls::Settings::LoadMutual(Roots,Credential,Secret,Error);
    OPENSSL_cleanse(Credential.data(),Credential.size());OPENSSL_cleanse(Secret.data(),Secret.size());
    if(!Tls)throw std::runtime_error("InvalidWorkstationProfile");
    Credential=ReadFile(Config.at("ControlPkcs12File").get<std::string>(),262144,true);Secret=Password(Config.at("ControlPassword"));
    Owner->ControlTls=Lui::Tls::Settings::LoadClient(ReadFile(Config.at("ControlCaFile").get<std::string>()),Credential,Secret,Error);
    OPENSSL_cleanse(Credential.data(),Credential.size());OPENSSL_cleanse(Secret.data(),Secret.size());
    if(!Owner->ControlTls || Lui::Http::ParseUrl(Config.at("IntrospectionEndpoint").get<std::string>(),Owner->ControlUrl)!=Lui::Http::ErrorCode::None || !Owner->ControlUrl.Secure)
        throw std::runtime_error("InvalidWorkstationProfile");
    asio::error_code ErrorCode;Owner->ControlAddress=asio::ip::make_address(Config.at("ControlAddress").get<std::string>(),ErrorCode);
    if(ErrorCode || !Owner->ControlAddress.is_loopback())throw std::runtime_error("InvalidWorkstationProfile");
    TimeSample Now;if(!Owner->Time.Read(Now))throw std::runtime_error("WorkstationTimeUnavailable");
    if(Owner->Published && (Owner->Profile.ExpiresAtUtcMs<=Now.UtcMs || Owner->Profile.ExpiresAtUtcMs-Now.UtcMs>24000))throw std::runtime_error("InvalidWorkstationProfile");
    Owner->Tokens=std::make_unique<AccessTokenOwner>(Owner->Time,Owner->Profile);
    const LuiNativeServiceV2 Service{sizeof(Service),2,"Workstation",Methods,6,3,LUI_CAPABILITY_HOST_SERVICES,1,0};
    const LuiNativeProviderV2 Callbacks{sizeof(Callbacks),2,Start,Cancel,CloseHandle,Shutdown,Poll,Destroy};
    auto Box=std::make_unique<std::shared_ptr<struct Owner>>(Owner);
    if(Lui_RegisterNativeServiceV2(Runtime,&Service,&Callbacks,Box.get(),&Owner->Host))throw std::runtime_error("WorkstationUnavailable");
    Box.release();Runtime->TlsSettings=std::move(Tls);Runtime->WorkstationOwner=Owner;
    Owner->Worker=std::thread([Owner]{Owner->Run();});
}
}
