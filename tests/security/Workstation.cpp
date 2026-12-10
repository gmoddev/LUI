#include "AccessTokens.h"
#include "TlsPeer.h"
#include "HostTime.h"
#include "Authority.h"
#include <openssl/ssl.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include <jwt-cpp/traits/nlohmann-json/traits.h>
#include <iostream>
#include <functional>
#include <stdexcept>
#include <ctime>

using namespace Lui::Security;
namespace {
using Json=nlohmann::json;
size_t Cases=0,Assertions=0;
void Check(bool Value) { ++Assertions; if(!Value)throw std::runtime_error("assertion"); }
void Check(Status Value, Status Expected=Status::Ok) { Check(Value==Expected); }
void Run(const char* Name,const std::function<void()>& Body) { Body(); ++Cases; std::cout<<"[LUI:Workstation] Passed "<<Name<<"\n"; }
struct Clock:TimeSource {
    TimeSample Now{}; bool Available=true;
    Clock() { Check(ReadSystemTime(Now)); }
    bool Read(TimeSample& Output) noexcept override { Output={}; return Available && ReadSystemTime(Output); }
};
using Key=std::unique_ptr<EVP_PKEY,decltype(&EVP_PKEY_free)>;
using Certificate=std::unique_ptr<X509,decltype(&X509_free)>;
Key NewKey() { Key Result(EVP_RSA_gen(2048),EVP_PKEY_free); Check(bool(Result)); return Result; }
void Extension(X509* Cert,X509* Issuer,int Name,const char* Text) {
    X509V3_CTX Context{}; X509V3_set_ctx(&Context,Issuer,Cert,nullptr,nullptr,0);
    std::unique_ptr<X509_EXTENSION,decltype(&X509_EXTENSION_free)> Item(X509V3_EXT_conf_nid(nullptr,&Context,Name,Text),X509_EXTENSION_free);
    Check(bool(Item)); Check(X509_add_ext(Cert,Item.get(),-1)==1);
}
Certificate NewCertificate(EVP_PKEY* Public, int Serial, X509* Issuer, EVP_PKEY* Signer, bool Ca, bool Server=false) {
    Certificate Result(X509_new(),X509_free); Check(bool(Result)); X509_set_version(Result.get(),2);
    ASN1_INTEGER_set(X509_get_serialNumber(Result.get()),Serial); Check(X509_set_pubkey(Result.get(),Public)==1);
    X509_gmtime_adj(X509_getm_notBefore(Result.get()),-3600); X509_gmtime_adj(X509_getm_notAfter(Result.get()),3600);
    X509_NAME_add_entry_by_txt(X509_get_subject_name(Result.get()),"CN",MBSTRING_ASC,reinterpret_cast<const unsigned char*>(Ca?"Synthetic CA":Server?"localhost":"Synthetic Device"),-1,-1,0);
    X509_set_issuer_name(Result.get(),Issuer?X509_get_subject_name(Issuer):X509_get_subject_name(Result.get()));
    Extension(Result.get(),Issuer?Issuer:Result.get(),NID_basic_constraints,Ca?"critical,CA:TRUE":"critical,CA:FALSE");
    Extension(Result.get(),Issuer?Issuer:Result.get(),NID_key_usage,Ca?"critical,keyCertSign,cRLSign":"critical,digitalSignature,keyEncipherment");
    if(!Ca)Extension(Result.get(),Issuer,NID_ext_key_usage,Server?"serverAuth":"clientAuth");
    Check(X509_sign(Result.get(),Signer?Signer:Public,EVP_sha256())>0); return Result;
}
std::string Pem(X509* Cert) {
    std::unique_ptr<BIO,decltype(&BIO_free)> Output(BIO_new(BIO_s_mem()),BIO_free); Check(bool(Output));
    Check(PEM_write_bio_X509(Output.get(),Cert)==1); char* Bytes=nullptr; const auto Size=BIO_get_mem_data(Output.get(),&Bytes);
    return {Bytes,static_cast<size_t>(Size)};
}
struct Pki {
    Key CaKey=NewKey(),ServerKey=NewKey(),ClientKey=NewKey();
    Certificate Ca=NewCertificate(CaKey.get(),1,nullptr,nullptr,true);
    Certificate Server=NewCertificate(ServerKey.get(),2,Ca.get(),CaKey.get(),false,true);
    Certificate Client=NewCertificate(ClientKey.get(),3,Ca.get(),CaKey.get(),false);
    std::string Crl(uint64_t Revision=1,bool Revoked=false,bool Expired=false) {
        std::unique_ptr<X509_CRL,decltype(&X509_CRL_free)> Value(X509_CRL_new(),X509_CRL_free); Check(bool(Value));
        X509_CRL_set_version(Value.get(),1); X509_CRL_set_issuer_name(Value.get(),X509_get_subject_name(Ca.get()));
        std::unique_ptr<ASN1_TIME,decltype(&ASN1_TIME_free)> First(ASN1_TIME_adj(nullptr,std::time(nullptr),0,-60),ASN1_TIME_free);
        std::unique_ptr<ASN1_TIME,decltype(&ASN1_TIME_free)> Last(ASN1_TIME_adj(nullptr,std::time(nullptr),0,Expired?-1:600),ASN1_TIME_free);
        Check(X509_CRL_set1_lastUpdate(Value.get(),First.get())==1); Check(X509_CRL_set1_nextUpdate(Value.get(),Last.get())==1);
        std::unique_ptr<ASN1_INTEGER,decltype(&ASN1_INTEGER_free)> Number(ASN1_INTEGER_new(),ASN1_INTEGER_free);
        Check(ASN1_INTEGER_set_uint64(Number.get(),Revision)==1); Check(X509_CRL_add1_ext_i2d(Value.get(),NID_crl_number,Number.get(),0,0)==1);
        if(Revoked) {
            X509_REVOKED* Entry=X509_REVOKED_new(); Check(Entry!=nullptr);
            X509_REVOKED_set_serialNumber(Entry,X509_get_serialNumber(Client.get())); X509_REVOKED_set_revocationDate(Entry,First.get());
            Check(X509_CRL_add0_revoked(Value.get(),Entry)==1); X509_CRL_sort(Value.get());
        }
        Check(X509_CRL_sign(Value.get(),CaKey.get(),EVP_sha256())>0);
        std::unique_ptr<BIO,decltype(&BIO_free)> Output(BIO_new(BIO_s_mem()),BIO_free); Check(bool(Output));
        Check(PEM_write_bio_X509_CRL(Output.get(),Value.get())==1); char* Bytes=nullptr; auto Size=BIO_get_mem_data(Output.get(),&Bytes);
        return {Bytes,static_cast<size_t>(Size)};
    }
};
struct Pair {
    std::unique_ptr<SSL_CTX,decltype(&SSL_CTX_free)> ServerContext{SSL_CTX_new(TLS_server_method()),SSL_CTX_free},ClientContext{SSL_CTX_new(TLS_client_method()),SSL_CTX_free};
    std::unique_ptr<SSL,decltype(&SSL_free)> Server{nullptr,SSL_free},Client{nullptr,SSL_free};
    explicit Pair(Pki& Identity) {
        Check(bool(ServerContext) && bool(ClientContext));
        for(auto* Context:{ServerContext.get(),ClientContext.get()}) {
            Check(SSL_CTX_set_min_proto_version(Context,TLS1_3_VERSION)==1); Check(SSL_CTX_set_max_proto_version(Context,TLS1_3_VERSION)==1);
            SSL_CTX_set_options(Context,SSL_OP_NO_TICKET); SSL_CTX_set_session_cache_mode(Context,SSL_SESS_CACHE_OFF);
            Check(X509_STORE_add_cert(SSL_CTX_get_cert_store(Context),Identity.Ca.get())==1);
        }
        SSL_CTX_set_verify(ServerContext.get(),SSL_VERIFY_PEER|SSL_VERIFY_FAIL_IF_NO_PEER_CERT,nullptr);
        SSL_CTX_set_verify(ClientContext.get(),SSL_VERIFY_PEER,nullptr);
        Check(SSL_CTX_use_certificate(ServerContext.get(),Identity.Server.get())==1); Check(SSL_CTX_use_PrivateKey(ServerContext.get(),Identity.ServerKey.get())==1);
        Check(SSL_CTX_use_certificate(ClientContext.get(),Identity.Client.get())==1); Check(SSL_CTX_use_PrivateKey(ClientContext.get(),Identity.ClientKey.get())==1);
        Server.reset(SSL_new(ServerContext.get())); Client.reset(SSL_new(ClientContext.get())); Check(bool(Server) && bool(Client));
        BIO* A=nullptr; BIO* B=nullptr; Check(BIO_new_bio_pair(&A,65536,&B,65536)==1);
        SSL_set_bio(Server.get(),A,A); SSL_set_bio(Client.get(),B,B); SSL_set_accept_state(Server.get()); SSL_set_connect_state(Client.get());
        for(unsigned Round=0;Round<128 && (!SSL_is_init_finished(Server.get()) || !SSL_is_init_finished(Client.get()));++Round) {
            for(auto* Value:{Client.get(),Server.get()}) {
                const int Result=SSL_do_handshake(Value); const int Error=SSL_get_error(Value,Result);
                Check(Result==1 || Error==SSL_ERROR_WANT_READ || Error==SSL_ERROR_WANT_WRITE);
            }
        }
        Check(SSL_is_init_finished(Server.get()) && SSL_is_init_finished(Client.get()));
    }
};
std::string Sign(EVP_PKEY* Key,const std::string& Confirmation) {
    const auto Now=std::time(nullptr); auto Value=jwt::create<jwt::traits::nlohmann_json>()
        .set_type("at+jwt").set_key_id("key-1").set_issuer("https://issuer.invalid").set_subject("synthetic-operator")
        .set_audience("https://resource.invalid").set_issued_at(std::chrono::system_clock::from_time_t(Now))
        .set_expires_at(std::chrono::system_clock::from_time_t(Now+60));
    Value.set_payload_claim("client_id",jwt::basic_claim<jwt::traits::nlohmann_json>(std::string("synthetic-client")));
    Value.set_payload_claim("jti",jwt::basic_claim<jwt::traits::nlohmann_json>(std::string("synthetic-id")));
    if(!Confirmation.empty())Value.set_payload_claim("cnf",jwt::basic_claim<jwt::traits::nlohmann_json>(Json{{"x5t#S256",Confirmation}}));
    return Value.sign(jwt::algorithm::rsa(jwt::helper::evp_pkey_handle(EVP_PKEY_dup(Key)),EVP_sha256,"RS256"));
}
AccessTokenProfile Profile(Pki& Identity) {
    std::unique_ptr<BIO,decltype(&BIO_free)> Output(BIO_new(BIO_s_mem()),BIO_free); Check(bool(Output));
    Check(PEM_write_bio_PUBKEY(Output.get(),Identity.CaKey.get())==1); char* Bytes=nullptr; auto Size=BIO_get_mem_data(Output.get(),&Bytes);
    return {"synthetic-issuer","https://issuer.invalid","https://resource.invalid","trust-1",static_cast<int64_t>(std::time(nullptr)+600)*1000,300,300,{{"key-1",std::string(Bytes,static_cast<size_t>(Size))}}};
}
}
int main() {
    try {
        Pki Identity; Pair Transport(Identity); Clock Time;
        auto Trust=std::make_shared<PeerTrust>(Time,Pem(Identity.Ca.get()),Identity.Crl());
        std::unique_ptr<TlsPeer> Captured; Check(Trust->Capture(Transport.Server.get(),Captured));
        std::shared_ptr<const TlsPeer> Peer=std::move(Captured);
        Run("actual TLS13 mutual certificate possession and exporter binding",[&] {
            Check(Peer->GetCertificateThumbprint().size()==43 && Peer->GetChannelBinding().size()==43);
            Check(Trust->Validate(*Peer)); std::unique_ptr<TlsPeer> Invalid;
            Check(Trust->Capture(Transport.Client.get(),Invalid),Status::Denied); Check(!Invalid);
            Pair Other(Identity); Check(Trust->Capture(Other.Server.get(),Invalid));
            Check(Invalid->GetCertificateThumbprint()==Peer->GetCertificateThumbprint()); Check(Invalid->GetChannelBinding()!=Peer->GetChannelBinding());
        });
        Run("separate certificate-bound token session and normal bearer refusal",[&] {
            AccessTokenOwner Owner(Time,Profile(Identity)); std::unique_ptr<AccessSession> Session;
            const auto Token=Sign(Identity.CaKey.get(),Peer->GetCertificateThumbprint());
            Check(Owner.OpenCertificateBound(Token,Trust,Peer,1000,Session));
            SessionBinding Binding{"https://resource.invalid",Peer->GetCertificateThumbprint(),Peer->GetChannelBinding()}; AccessSessionSnapshot Value;
            Check(Session->Validate(Binding,Value)); Check(Value.Session.Principal.Subject=="synthetic-operator"); Session.reset();
            Check(Owner.Open(Token,Binding,1000,Session),Status::Denied);
            Check(Owner.OpenCertificateBound(Sign(Identity.CaKey.get(),""),Trust,Peer,1000,Session),Status::Denied);
            Check(Owner.OpenCertificateBound(Sign(Identity.CaKey.get(),std::string(43,'a')),Trust,Peer,1000,Session),Status::Denied);
            Check(Owner.GetStatistics().Sessions==0);
        });
        Run("actual cross-channel substitution denied after token verification",[&] {
            Pair Other(Identity); std::unique_ptr<TlsPeer> Second; Check(Trust->Capture(Other.Server.get(),Second));
            AccessTokenOwner Owner(Time,Profile(Identity)); std::unique_ptr<AccessSession> Session;
            Check(Owner.OpenCertificateBound(Sign(Identity.CaKey.get(),Peer->GetCertificateThumbprint()),Trust,Peer,1000,Session));
            AccessSessionSnapshot Value;
            Check(Session->Validate({"https://resource.invalid",Second->GetCertificateThumbprint(),Second->GetChannelBinding()},Value),Status::Denied);
        });
        Run("signed CRL revocation invalidates already captured session",[&] {
            auto Source=std::make_shared<PeerTrust>(Time,Pem(Identity.Ca.get()),Identity.Crl());
            AccessTokenOwner Owner(Time,Profile(Identity)); std::unique_ptr<AccessSession> Session;
            Check(Owner.OpenCertificateBound(Sign(Identity.CaKey.get(),Peer->GetCertificateThumbprint()),Source,Peer,1000,Session));
            Check(Source->ReplaceCrl(Identity.Crl(2,true))); AccessSessionSnapshot Value;
            Check(Session->Validate({"https://resource.invalid",Peer->GetCertificateThumbprint(),Peer->GetChannelBinding()},Value),Status::Denied);
            Check(Value.ClientId.empty()); Check(Source->ReplaceCrl(Identity.Crl(1)),Status::Denied);
            Check(Source->Validate(*Peer),Status::Denied);
        });
        Run("missing expired unsigned or unavailable CRL refuses",[&] {
            for(const auto& Crl:std::vector<std::string>{std::string{},std::string("not a CRL"),Identity.Crl(1,false,true)}) {
                PeerTrust Source(Time,Pem(Identity.Ca.get()),Crl); std::unique_ptr<TlsPeer> Value;
                Check(Source.Capture(Transport.Server.get(),Value),Status::Denied); Check(!Value);
            }
            PeerTrust Source(Time,Pem(Identity.Ca.get()),Identity.Crl()); Check(Source.ReplaceCrl("unavailable"),Status::Denied);
            Check(Source.Validate(*Peer),Status::Denied);
        });
        Run("wrong pinned CA refuses despite completed TLS handshake",[&] {
            Pki Other; PeerTrust Source(Time,Pem(Other.Ca.get()),Other.Crl()); std::unique_ptr<TlsPeer> Value;
            Check(Source.Capture(Transport.Server.get(),Value),Status::Denied); Check(!Value);
        });
        Run("fresh security time required for peer verification",[&] {
            Clock Unavailable; Unavailable.Available=false; PeerTrust Source(Unavailable,Pem(Identity.Ca.get()),Identity.Crl()); std::unique_ptr<TlsPeer> Value;
            Check(Source.Capture(Transport.Server.get(),Value),Status::ClockUnavailable); Check(!Value);
        });
        Run("read-only actual Linux synchronization observation no fallback",[&] {
            HostTimeSource Source; TimeSample Now; const bool Available=Source.Read(Now); const auto Observation=Source.GetObservation();
            std::cout<<"[LUI:Workstation] LiveHostTime available="<<Available<<" state="<<Observation.State<<" status="<<Observation.Status<<" maxerror_us="<<Observation.MaximumErrorUs<<" esterror_us="<<Observation.EstimatedErrorUs<<"\n";
            Check(!Available || (Now.UtcMs>0 && Observation.State==0 && Observation.MaximumErrorUs<=1000000));
            HostTimeSource Invalid(0); Check(!Invalid.Read(Now)); Check(Now.UtcMs==0);
        });
        Run("authority changes invalidate captured output before DB work",[&] {
            AuthorityGate Gate; std::unique_ptr<OutputLease> Old, Current; std::unique_ptr<AuthorityChange> Change;
            Check(Gate.Capture(Old)); Check(Gate.BeginChange(Change));
            unsigned Admitted=0; Check(Gate.Admit(*Old,[&]{++Admitted;}),Status::Denied); Check(Admitted==0);
            Check(Gate.Capture(Current),Status::Denied); Check(Gate.CompleteChange(*Change));
            Check(Gate.Capture(Current)); Check(Gate.Admit(*Current,[&]{++Admitted;})); Check(Admitted==1);
            Check(Gate.Admit(*Current,[&]{++Admitted;}),Status::Denied); Check(Admitted==1);
        });
        Run("provisional output belongs to the same pending change",[&] {
            AuthorityGate Gate,Other;std::unique_ptr<AuthorityChange> Change,Foreign;
            std::unique_ptr<OutputLease> Pending,Ready,Abandoned;
            Check(Gate.BeginChange(Change));Check(Other.BeginChange(Foreign));
            Check(Gate.CaptureForChange(*Foreign,Pending),Status::Denied);
            Check(Gate.CaptureForChange(*Change,Pending));Check(Gate.CaptureForChange(*Change,Ready));
            unsigned Admitted=0;Check(Gate.Admit(*Pending,[&]{++Admitted;}),Status::Denied);
            Check(Gate.CompleteChange(*Change));Check(Gate.Admit(*Ready,[&]{++Admitted;}));Check(Admitted==1);
            Check(Gate.Admit(*Pending,[&]{++Admitted;}),Status::Denied);
            Check(Gate.CaptureForChange(*Change,Ready),Status::Denied);
            Check(Gate.BeginChange(Change));Check(Gate.CaptureForChange(*Change,Abandoned));Change.reset();
            Check(Gate.BeginChange(Change));Check(Gate.CompleteChange(*Change));
            Check(Gate.Admit(*Abandoned,[&]{++Admitted;}),Status::Denied);Check(Admitted==1);
        });
        Run("uncertain abandoned authority change stays blocked until new reconciliation",[&] {
            AuthorityGate Gate; std::unique_ptr<OutputLease> Lease; std::unique_ptr<AuthorityChange> Change;
            Check(Gate.Capture(Lease)); Check(Gate.BeginChange(Change)); Change.reset();
            std::unique_ptr<OutputLease> New; Check(Gate.Capture(New),Status::Denied);
            Check(Gate.BeginChange(Change)); Check(Gate.CompleteChange(*Change)); Check(Gate.Capture(New));
            Check(Gate.Admit(*Lease,[]{throw std::runtime_error("must not run");}),Status::Denied);
            Gate.Close(); Check(Gate.Admit(*New,[]{throw std::runtime_error("must not run");}),Status::Denied);
        });
        std::cout<<"[LUI:Workstation] Completed cases="<<Cases<<" assertions="<<Assertions<<"; memory-BIO TLS, not actual host/transport admission\n"; return 0;
    } catch(const std::exception&) { std::cerr<<"[LUI:Workstation] Failed case="<<(Cases+1)<<" assertions="<<Assertions<<"\n"; return 1; }
}
