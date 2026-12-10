#include "TlsPeer.h"
#include <openssl/ssl.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include <algorithm>
#include <mutex>

namespace Lui::Security {
namespace {
std::string Base64Url(const unsigned char* Bytes, size_t Size) {
    std::string Value(4*((Size+2)/3),'\0');
    const int Count=EVP_EncodeBlock(reinterpret_cast<unsigned char*>(Value.data()),Bytes,static_cast<int>(Size));
    if(Count<0)return {};
    Value.resize(static_cast<size_t>(Count));
    while(!Value.empty() && Value.back()=='=')Value.pop_back();
    std::replace(Value.begin(),Value.end(),'+','-'); std::replace(Value.begin(),Value.end(),'/','_'); return Value;
}
bool RemainingWhitespace(BIO* Input) {
    char Buffer[128]; int Count;
    while((Count=BIO_read(Input,Buffer,sizeof(Buffer)))>0)
        for(int Index=0;Index<Count;++Index)if(Buffer[Index]!=' ' && Buffer[Index]!='\r' && Buffer[Index]!='\n' && Buffer[Index]!='\t')return false;
    return true;
}
}
namespace Detail {
struct PeerTrustState {
    std::mutex Mutex;
    TimeGuard Clock;
    std::unique_ptr<X509,decltype(&X509_free)> RootCertificate{nullptr,X509_free};
    std::unique_ptr<X509_STORE,decltype(&X509_STORE_free)> Roots{nullptr,X509_STORE_free};
    std::unique_ptr<X509_CRL,decltype(&X509_CRL_free)> Crl{nullptr,X509_CRL_free};
    bool Closed=false;
    uint64_t CrlNumber=0;
    std::string CrlBytes;
    explicit PeerTrustState(TimeSource& Source):Clock(Source) {}
    bool LoadCrl(const std::string& Pem) {
        Crl.reset();
        if(Pem.empty() || Pem.size()>262144 || Pem.rfind("-----BEGIN X509 CRL-----",0)!=0)return false;
        std::unique_ptr<BIO,decltype(&BIO_free)> Input(BIO_new_mem_buf(Pem.data(),static_cast<int>(Pem.size())),BIO_free);
        if(!Input)return false;
        Crl.reset(PEM_read_bio_X509_CRL(Input.get(),nullptr,nullptr,nullptr));
        if(!Crl || !RootCertificate || !RemainingWhitespace(Input.get()) || !X509_CRL_get0_nextUpdate(Crl.get())) { Crl.reset(); return false; }
        std::unique_ptr<EVP_PKEY,decltype(&EVP_PKEY_free)> Key(X509_get_pubkey(RootCertificate.get()),EVP_PKEY_free);
        std::unique_ptr<ASN1_INTEGER,decltype(&ASN1_INTEGER_free)> Number(
            static_cast<ASN1_INTEGER*>(X509_CRL_get_ext_d2i(Crl.get(),NID_crl_number,nullptr,nullptr)),ASN1_INTEGER_free);
        uint64_t Revision=0;
        if(!Key || X509_CRL_verify(Crl.get(),Key.get())!=1 ||
           X509_NAME_cmp(X509_CRL_get_issuer(Crl.get()),X509_get_subject_name(RootCertificate.get()))!=0 ||
           !Number || ASN1_INTEGER_get_uint64(&Revision,Number.get())!=1 || !Revision || Revision<CrlNumber ||
           (Revision==CrlNumber && Pem!=CrlBytes)) { Crl.reset(); return false; }
        CrlNumber=Revision; CrlBytes=Pem;
        return true;
    }
    Status ReadPeer(SSL* Transport, std::string& Certificate, std::string& Channel) {
        Certificate.clear(); Channel.clear();
        if(Closed || !Roots || !Crl)return Status::Denied;
        TimeSample Now; auto Result=Clock.Read(Now); if(Result!=Status::Ok)return Result;
        if(!Transport || !SSL_is_server(Transport) || !SSL_is_init_finished(Transport) || SSL_session_reused(Transport) ||
           SSL_version(Transport)!=TLS1_3_VERSION || SSL_get_shutdown(Transport) ||
           (SSL_get_verify_mode(Transport)&(SSL_VERIFY_PEER|SSL_VERIFY_FAIL_IF_NO_PEER_CERT))!=(SSL_VERIFY_PEER|SSL_VERIFY_FAIL_IF_NO_PEER_CERT) ||
           SSL_get_verify_result(Transport)!=X509_V_OK)return Status::Denied;
        std::unique_ptr<X509,decltype(&X509_free)> Leaf(SSL_get1_peer_certificate(Transport),X509_free);
        if(!Leaf)return Status::Denied;
        std::unique_ptr<X509_STORE_CTX,decltype(&X509_STORE_CTX_free)> Context(X509_STORE_CTX_new(),X509_STORE_CTX_free);
        if(!Context || X509_STORE_CTX_init(Context.get(),Roots.get(),Leaf.get(),SSL_get_peer_cert_chain(Transport))!=1)return Status::CryptoUnavailable;
        X509_STORE_CTX_set_purpose(Context.get(),X509_PURPOSE_SSL_CLIENT);
        X509_STORE_CTX_set_time(Context.get(),0,static_cast<time_t>(Now.UtcMs/1000));
        X509_VERIFY_PARAM_set_depth(X509_STORE_CTX_get0_param(Context.get()),8);
        // Verify certificate authority/path, then use OpenSSL's CRL verification
        // through a per-operation CRL stack. Missing/expired/invalid CRL denies.
        STACK_OF(X509_CRL)* Crls=sk_X509_CRL_new_null();
        if(!Crls)return Status::CryptoUnavailable;
        sk_X509_CRL_push(Crls,Crl.get()); X509_STORE_CTX_set0_crls(Context.get(),Crls);
        X509_VERIFY_PARAM_set_flags(X509_STORE_CTX_get0_param(Context.get()),X509_V_FLAG_CRL_CHECK);
        const int Verified=X509_verify_cert(Context.get());
        // set0_crls borrows this stack for verification; it does not own the CRL.
        X509_STORE_CTX_set0_crls(Context.get(),nullptr); sk_X509_CRL_free(Crls);
        if(Verified!=1)return Status::Denied;
        unsigned char Digest[32], Exporter[32]; unsigned int Length=0;
        if(X509_digest(Leaf.get(),EVP_sha256(),Digest,&Length)!=1 || Length!=sizeof(Digest) ||
           SSL_export_keying_material(Transport,Exporter,sizeof(Exporter),"EXPORTER-Channel-Binding",sizeof("EXPORTER-Channel-Binding")-1,nullptr,0,0)!=1)return Status::CryptoUnavailable;
        Certificate=Base64Url(Digest,sizeof(Digest)); Channel=Base64Url(Exporter,sizeof(Exporter));
        OPENSSL_cleanse(Exporter,sizeof(Exporter));
        return Certificate.empty() || Channel.empty()?Status::CryptoUnavailable:Status::Ok;
    }
};
}
PeerTrust::PeerTrust(TimeSource& Source, const std::string& RootsPem, const std::string& CrlPem)
    :State(std::make_unique<Detail::PeerTrustState>(Source)) {
    // This bounded workstation profile uses one explicitly provisioned CA. It
    // does not parse arbitrary certificates as roots or inherit public OS roots.
    if(RootsPem.empty() || RootsPem.size()>262144 || RootsPem.rfind("-----BEGIN CERTIFICATE-----",0)!=0)return;
    std::unique_ptr<BIO,decltype(&BIO_free)> Input(BIO_new_mem_buf(RootsPem.data(),static_cast<int>(RootsPem.size())),BIO_free);
    if(!Input)return;
    std::unique_ptr<X509,decltype(&X509_free)> Root(PEM_read_bio_X509(Input.get(),nullptr,nullptr,nullptr),X509_free);
    if(!Root || !RemainingWhitespace(Input.get()) || X509_check_ca(Root.get())<=0)return;
    State->Roots.reset(X509_STORE_new());
    if(!State->Roots || X509_STORE_add_cert(State->Roots.get(),Root.get())!=1) { State->Roots.reset(); return; }
    State->RootCertificate=std::move(Root);
    State->LoadCrl(CrlPem);
}
PeerTrust::~PeerTrust()=default;
Status PeerTrust::Capture(SSL* Transport, std::unique_ptr<TlsPeer>& Output) {
    Output.reset(); std::lock_guard<std::mutex> Lock(State->Mutex);
    auto Value=std::unique_ptr<TlsPeer>(new TlsPeer());
    auto Result=State->ReadPeer(Transport,Value->CertificateThumbprint,Value->ChannelBinding);
    if(Result==Status::Ok) {
        if(SSL_up_ref(Transport)!=1)return Status::CryptoUnavailable;
        Value->Transport=std::shared_ptr<SSL>(Transport,SSL_free); Output=std::move(Value);
    }
    return Result;
}
Status PeerTrust::Validate(const TlsPeer& Peer) {
    std::lock_guard<std::mutex> Lock(State->Mutex); std::string Certificate, Channel;
    auto Result=State->ReadPeer(Peer.Transport.get(),Certificate,Channel);
    if(Result==Status::Ok && (Certificate!=Peer.CertificateThumbprint || Channel!=Peer.ChannelBinding))return Status::Denied;
    return Result;
}
Status PeerTrust::ReplaceCrl(const std::string& CrlPem) {
    std::lock_guard<std::mutex> Lock(State->Mutex);
    if(State->Closed)return Status::Denied;
    return State->LoadCrl(CrlPem)?Status::Ok:Status::Denied;
}
void PeerTrust::Close() { std::lock_guard<std::mutex> Lock(State->Mutex); State->Closed=true; }
}
