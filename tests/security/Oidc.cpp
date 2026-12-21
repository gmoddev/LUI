#include "Oidc.h"
#include <atomic>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <jwt-cpp/traits/nlohmann-json/traits.h>
#include <openssl/pem.h>

using namespace Lui::Security;
namespace {
using Json=nlohmann::json;
size_t Assertions=0, Cases=0;
void Check(bool Value) { ++Assertions; if(!Value)throw std::runtime_error("assertion failed"); }
void Check(Status Actual, Status Expected=Status::Ok) { Check(Actual==Expected); }
struct ManualTime:TimeSource {
    TimeSample Value{1800000000000LL,1000};
    unsigned Reads=0, AdvanceAt=0, FailAt=0;
    uint64_t AdvanceMs=0;
    bool Available=true;
    bool Read(TimeSample& Output) noexcept override {
        ++Reads;
        if(Reads==AdvanceAt)Advance(AdvanceMs);
        Output=Value; return Available && Reads!=FailAt;
    }
    void Advance(uint64_t Ms) { Value.UtcMs+=static_cast<int64_t>(Ms); Value.ElapsedMs+=Ms; }
};
SessionBinding Recipient{"synthetic-center","synthetic-device","synthetic-channel"};
struct KeyPair {
    jwt::helper::evp_pkey_handle Key;
    std::string Public;
    explicit KeyPair(unsigned Bits=2048):Key(EVP_RSA_gen(Bits)) {
        Check(bool(Key));
        std::unique_ptr<BIO,decltype(&BIO_free)> Output(BIO_new(BIO_s_mem()),BIO_free);
        Check(bool(Output)); Check(PEM_write_bio_PUBKEY(Output.get(),Key.get())==1);
        char* Bytes=nullptr; auto Size=BIO_get_mem_data(Output.get(),&Bytes); Public.assign(Bytes,static_cast<size_t>(Size));
    }
    std::string Sign(const Json& Header,const Json& Claims) const {
        auto Builder=jwt::create<jwt::traits::nlohmann_json>();
        for(const auto& Item:Header.items())Builder.set_header_claim(Item.key(),jwt::basic_claim<jwt::traits::nlohmann_json>(Item.value()));
        for(const auto& Item:Claims.items())Builder.set_payload_claim(Item.key(),jwt::basic_claim<jwt::traits::nlohmann_json>(Item.value()));
        return Builder.sign(jwt::algorithm::rsa(Key,EVP_sha256,"RS256"));
    }
    std::string SignRaw(const std::string& Header,const std::string& Payload) const {
        auto Encode=[](const std::string& Input) { return jwt::base::trim<jwt::alphabet::base64url>(jwt::base::encode<jwt::alphabet::base64url>(Input)); };
        const auto Data=Encode(Header)+"."+Encode(Payload);
        std::error_code Error; const auto Signature=jwt::algorithm::rsa(Key,EVP_sha256,"RS256").sign(Data,Error);
        Check(!Error); return Data+"."+Encode(Signature);
    }
};
OidcProfile Profile(const KeyPair& Key) {
    return {"synthetic-idp","https://issuer.invalid","synthetic-client","trust-1",1800000600000LL,300,300,{{"key-1",Key.Public}}};
}
Json Header() { return {{"alg","RS256"},{"kid","key-1"},{"typ","JWT"}}; }
Json Claims(const OidcExchange& Exchange) {
    return {{"iss","https://issuer.invalid"},{"sub","synthetic-subject"},{"aud","synthetic-client"},
        {"nonce",Exchange.GetNonce()},{"exp",1800000300LL},{"iat",1800000000LL},{"auth_time",1800000000LL}};
}
bool Empty(const OidcEvidence& Value) { return Value.Principal.Subject.empty() && Value.TrustRevision.empty() && Value.IssuedAtUtcMs==0; }
void Run(const char* Name,const std::function<void()>& Body) { Body(); ++Cases; std::cout<<"[LUI:Identity] Passed "<<Name<<"\n"; }
}
int main() {
    try {
        KeyPair Key, Other;
        Run("real signature and narrow evidence into existing sessions",[&] {
            ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
            Check(Verifier.Begin(Recipient,Exchange)); Check(Exchange->GetNonce().size()==64);
            OidcEvidence Evidence; Check(Exchange->Complete(Key.Sign(Header(),Claims(*Exchange)),Recipient,Evidence));
            Check(Evidence.Principal.Subject=="synthetic-subject" && Evidence.Binding.Channel==Recipient.Channel && Evidence.TrustRevision=="trust-1");
            SessionStore Sessions(Time); Token Session{}; Snapshot Value;
            Check(Sessions.Create(Evidence.Principal,Evidence.Binding,1000,Session)); Check(Sessions.Validate(Session,Recipient,Value));
            Check(Sessions.Revoke(Session)); Check(Sessions.GetStatistics().Sessions==0); Check(Verifier.GetPending()==0);
        });
        Run("single use and nonce uniqueness",[&] {
            ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> First, Second;
            Check(Verifier.Begin(Recipient,First)); Check(Verifier.Begin(Recipient,Second)); Check(First->GetNonce()!=Second->GetNonce());
            const auto Token=Key.Sign(Header(),Claims(*First)); OidcEvidence Evidence;
            Check(First->Complete(Token,Recipient,Evidence)); Check(First->Complete(Token,Recipient,Evidence),Status::Denied); Check(Empty(Evidence));
            Check(Second->Complete(Token,Recipient,Evidence),Status::Denied); Check(Verifier.GetPending()==0);
        });
        Run("rejection burns exchange and clears evidence",[&] {
            ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
            Check(Verifier.Begin(Recipient,Exchange)); auto Token=Key.Sign(Header(),Claims(*Exchange));
            OidcEvidence Evidence; Evidence.Principal.Subject="must-clear";
            Check(Exchange->Complete("malformed",Recipient,Evidence),Status::Denied); Check(Empty(Evidence));
            Check(Exchange->Complete(Token,Recipient,Evidence),Status::Denied); Check(Verifier.GetPending()==0);
        });
        Run("wrong issuer client nonce subject and authorized party",[&] {
            for(const auto& Field:std::vector<std::string>{"iss","aud","nonce","sub","azp"}) {
                ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
                Check(Verifier.Begin(Recipient,Exchange)); auto Payload=Claims(*Exchange); Payload[Field]=Field=="sub"?"":"other";
                OidcEvidence Evidence; Check(Exchange->Complete(Key.Sign(Header(),Payload),Recipient,Evidence),Status::Denied); Check(Empty(Evidence));
            }
        });
        Run("signature key id algorithm and token type",[&] {
            for(unsigned Mode=0;Mode<7;++Mode) {
                ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
                Check(Verifier.Begin(Recipient,Exchange)); auto H=Header(); auto C=Claims(*Exchange); std::string Token;
                if(Mode==0)Token=Other.Sign(H,C);
                if(Mode==1) { H["kid"]="unknown-key"; Token=Key.Sign(H,C); }
                if(Mode==2) { H["typ"]="at+jwt"; Token=Key.Sign(H,C); }
                if(Mode==3) { H["jku"]="https://untrusted.invalid/keys"; Token=Key.Sign(H,C); }
                if(Mode==4) { H["crit"]=Json::array({"custom"}); Token=Key.Sign(H,C); }
                if(Mode==5) { H.erase("kid"); Token=Key.Sign(H,C); }
                if(Mode==6) {
                    auto Builder=jwt::create<jwt::traits::nlohmann_json>().set_key_id("key-1");
                    for(const auto& Item:C.items())Builder.set_payload_claim(Item.key(),jwt::basic_claim<jwt::traits::nlohmann_json>(Item.value()));
                    Token=Builder.sign(jwt::algorithm::hs256(Key.Public));
                }
                OidcEvidence Evidence; Check(Exchange->Complete(Token,Recipient,Evidence),Status::Denied); Check(Empty(Evidence));
            }
        });
        Run("required date claims type and conversion bounds",[&] {
            for(unsigned Mode=0;Mode<9;++Mode) {
                ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
                Check(Verifier.Begin(Recipient,Exchange)); auto C=Claims(*Exchange);
                if(Mode<3)C.erase(std::vector<std::string>{"exp","iat","auth_time"}[Mode]);
                if(Mode==3)C["exp"]=1800000000.5;
                if(Mode==4)C["exp"]="1800000300";
                if(Mode==5)C["exp"]=UINT64_MAX;
                if(Mode==6)C["nbf"]=4102444800LL;
                if(Mode==7)C["iat"]=-1;
                if(Mode==8)C["aud"]=Json::array({"synthetic-client"});
                OidcEvidence Evidence; Check(Exchange->Complete(Key.Sign(Header(),C),Recipient,Evidence),Status::Denied);
            }
        });
        Run("strict expiry future dates and authentication freshness",[&] {
            for(unsigned Mode=0;Mode<7;++Mode) {
                ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
                Check(Verifier.Begin(Recipient,Exchange)); auto C=Claims(*Exchange);
                if(Mode==0) { C["exp"]=1800000000LL; C["iat"]=1799999999LL; C["auth_time"]=1799999999LL; }
                if(Mode==1)C["iat"]=1800000001LL;
                if(Mode==2)C["nbf"]=1800000001LL;
                if(Mode==3)C["auth_time"]=1800000001LL;
                if(Mode==4)C["iat"]=1799999699LL;
                if(Mode==5)C["auth_time"]=1799999699LL;
                if(Mode==6) { C["iat"]=1799999999LL; C["auth_time"]=1800000000LL; }
                OidcEvidence Evidence; Check(Exchange->Complete(Key.Sign(Header(),C),Recipient,Evidence),Status::Denied);
            }
        });
        Run("expiry during signature verification clock callback",[&] {
            ManualTime Time; Time.AdvanceAt=3; Time.AdvanceMs=1000;
            OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
            Check(Verifier.Begin(Recipient,Exchange)); auto C=Claims(*Exchange); C["exp"]=1800000001LL;
            OidcEvidence Evidence; Check(Exchange->Complete(Key.Sign(Header(),C),Recipient,Evidence),Status::Denied); Check(Time.Reads==3);
        });
        Run("clock failure after signature and terminal fault",[&] {
            ManualTime Time; Time.FailAt=3; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
            Check(Verifier.Begin(Recipient,Exchange)); OidcEvidence Evidence;
            Check(Exchange->Complete(Key.Sign(Header(),Claims(*Exchange)),Recipient,Evidence),Status::ClockUnavailable); Check(Empty(Evidence));
            Check(Verifier.Begin(Recipient,Exchange),Status::ClockUnavailable); Check(!Exchange); Check(Verifier.GetPending()==0);
        });
        Run("single audience profile matching authorized party",[&] {
            ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
            Check(Verifier.Begin(Recipient,Exchange)); auto C=Claims(*Exchange); C["azp"]="synthetic-client";
            OidcEvidence Evidence; Check(Exchange->Complete(Key.Sign(Header(),C),Recipient,Evidence));
        });
        Run("evidence age deadlines survive delayed session consumption",[&] {
            for(unsigned Mode=0;Mode<2;++Mode) {
                ManualTime Time; auto P=Profile(Key);
                if(Mode==0)P.MaximumTokenAgeSeconds=1; else P.MaximumAuthenticationAgeSeconds=1;
                OidcVerifier Verifier(Time,P); std::unique_ptr<OidcExchange> Exchange; Check(Verifier.Begin(Recipient,Exchange));
                OidcEvidence Evidence; Check(Exchange->Complete(Key.Sign(Header(),Claims(*Exchange)),Recipient,Evidence));
                Check(Evidence.Principal.ExpiresAtUtcMs==Time.Value.UtcMs+1000);
                Time.Advance(1000); SessionStore Sessions(Time); Token Session{};
                Check(Sessions.Create(Evidence.Principal,Evidence.Binding,1000,Session),Status::InvalidInput); Check(Session==Token{});
            }
        });
        Run("duplicate keys and excessive nesting",[&] {
            for(unsigned Mode=0;Mode<3;++Mode) {
                ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
                Check(Verifier.Begin(Recipient,Exchange)); auto C=Claims(*Exchange); auto H=Header().dump(); std::string Payload=C.dump();
                if(Mode==0)Payload.insert(1,"\"sub\":\"other\",");
                if(Mode==1)H.insert(1,"\"alg\":\"none\",");
                if(Mode==2) { Json Nested=1; for(unsigned Depth=0;Depth<12;++Depth)Nested=Json{{"x",Nested}}; C["unused"]=Nested; Payload=C.dump(); }
                OidcEvidence Evidence; Check(Exchange->Complete(Key.SignRaw(H,Payload),Recipient,Evidence),Status::Denied);
            }
        });
        Run("oversized invalid encoding and unsigned tokens",[&] {
            for(const auto& Token:std::vector<std::string>{std::string(32769,'a'),"a.b.","a.b.c.d","a=.b.c","e30.e30.c","...."}) {
                ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange; Check(Verifier.Begin(Recipient,Exchange));
                OidcEvidence Evidence; Check(Exchange->Complete(Token,Recipient,Evidence),Status::Denied);
            }
        });
        Run("exact audience device channel binding",[&] {
            for(unsigned Mode=0;Mode<3;++Mode) {
                ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange; Check(Verifier.Begin(Recipient,Exchange));
                auto Expected=Recipient; if(Mode==0)Expected.Audience="other"; if(Mode==1)Expected.Device="other"; if(Mode==2)Expected.Channel="other";
                OidcEvidence Evidence; Check(Exchange->Complete(Key.Sign(Header(),Claims(*Exchange)),Expected,Evidence),Status::Denied);
            }
        });
        Run("profile validation and no interactive private-key intake",[&] {
            for(unsigned Mode=0;Mode<9;++Mode) {
                ManualTime Time; auto P=Profile(Key);
                if(Mode==0)P.Keys.push_back(P.Keys.front()); if(Mode==1)P.Keys[0].PublicPem="-----BEGIN PRIVATE KEY-----";
                if(Mode==2)P.Issuer="http://issuer.invalid"; if(Mode==3)P.MaximumTokenAgeSeconds=0;
                if(Mode==4)P.ClientId.clear(); if(Mode==5)P.Keys[0].PublicPem="-----BEGIN PUBLIC KEY-----\ninvalid\n-----END PUBLIC KEY-----";
                if(Mode==6)P.ExpiresAtUtcMs=0; if(Mode==7)P.Keys.clear();
                if(Mode==8)P.Keys[0].PublicPem+="\n-----BEGIN PRIVATE KEY-----\nsynthetic-non-key-marker\n-----END PRIVATE KEY-----\n";
                OidcVerifier Verifier(Time,P); std::unique_ptr<OidcExchange> Exchange; Check(Verifier.Begin(Recipient,Exchange),Status::InvalidInput); Check(!Exchange);
            }
            KeyPair Small(1024); ManualTime Time; OidcVerifier Weak(Time,Profile(Small)); std::unique_ptr<OidcExchange> Exchange;
            Check(Weak.Begin(Recipient,Exchange),Status::InvalidInput);
        });
        Run("captured profile unaffected by caller mutation",[&] {
            ManualTime Time; auto P=Profile(Key); OidcVerifier Verifier(Time,P);
            P.Provider="other"; P.Issuer="https://other.invalid"; P.Revision="changed"; P.Keys.clear();
            std::unique_ptr<OidcExchange> Exchange; Check(Verifier.Begin(Recipient,Exchange)); OidcEvidence Evidence;
            Check(Exchange->Complete(Key.Sign(Header(),Claims(*Exchange)),Recipient,Evidence));
            Check(Evidence.Principal.Provider=="synthetic-idp" && Evidence.TrustRevision=="trust-1");
        });
        Run("immutable profile rollover and expiry",[&] {
            ManualTime Time; auto P=Profile(Key); P.ExpiresAtUtcMs=Time.Value.UtcMs+1000;
            OidcVerifier Old(Time,P); std::unique_ptr<OidcExchange> Exchange; Check(Old.Begin(Recipient,Exchange));
            OidcEvidence Evidence; Check(Exchange->Complete(Key.Sign(Header(),Claims(*Exchange)),Recipient,Evidence));
            Check(Evidence.Principal.ExpiresAtUtcMs==P.ExpiresAtUtcMs);
            Time.Advance(1000); Check(Old.Begin(Recipient,Exchange),Status::Denied);
            P=Profile(Other); P.Revision="trust-2"; OidcVerifier New(Time,P); Check(New.Begin(Recipient,Exchange));
            auto C=Claims(*Exchange); C["iat"]=1800000001LL; C["auth_time"]=1800000001LL;
            Check(Exchange->Complete(Other.Sign(Header(),C),Recipient,Evidence)); Check(Evidence.TrustRevision=="trust-2");
        });
        Run("pending expiry close and destruction",[&] {
            ManualTime Time; auto Verifier=std::make_unique<OidcVerifier>(Time,Profile(Key)); std::unique_ptr<OidcExchange> Exchange;
            Check(Verifier->Begin(Recipient,Exchange)); auto Token=Key.Sign(Header(),Claims(*Exchange));
            Time.Advance(120000); OidcEvidence Evidence; Check(Exchange->Complete(Token,Recipient,Evidence),Status::Denied);
            Check(Verifier->GetPending()==0); Check(Verifier->Begin(Recipient,Exchange));
            Verifier->Close(); Check(Exchange->Complete(Key.Sign(Header(),Claims(*Exchange)),Recipient,Evidence),Status::Denied);
            Verifier.reset(); Exchange.reset();
        });
        Run("bounded pending capacity and abandoned retirement",[&] {
            ManualTime Time; OidcVerifier Verifier(Time,Profile(Key)); std::vector<std::unique_ptr<OidcExchange>> Pending(32);
            for(auto& Exchange:Pending)Check(Verifier.Begin(Recipient,Exchange));
            std::unique_ptr<OidcExchange> Extra; Check(Verifier.Begin(Recipient,Extra),Status::Capacity); Check(!Extra);
            Pending.clear(); Check(Verifier.GetPending()==0); Check(Verifier.Begin(Recipient,Extra)); Extra.reset(); Check(Verifier.GetPending()==0);
        });
        Run("actual concurrent single-use completion",[&] {
            ManualTime Time; OidcVerifier Verifier(Time,Profile(Key));
            for(unsigned Round=0;Round<16;++Round) {
                std::unique_ptr<OidcExchange> Exchange; Check(Verifier.Begin(Recipient,Exchange)); auto Token=Key.Sign(Header(),Claims(*Exchange));
                Status First{}, Second{}; OidcEvidence A,B; std::atomic<bool> Start{false};
                std::thread One([&] { while(!Start.load())std::this_thread::yield(); First=Exchange->Complete(Token,Recipient,A); });
                std::thread Two([&] { while(!Start.load())std::this_thread::yield(); Second=Exchange->Complete(Token,Recipient,B); });
                Start=true; One.join(); Two.join();
                Check((First==Status::Ok && Second==Status::Denied && Empty(B)) || (Second==Status::Ok && First==Status::Denied && Empty(A)));
                Check(Verifier.GetPending()==0);
            }
        });
        std::cout<<"[LUI:Identity] Completed cases="<<Cases<<" assertions="<<Assertions<<"; synthetic issuer, real signatures; no operational login\n"; return 0;
    } catch(const std::exception&) {
        std::cerr<<"[LUI:Identity] Failed case="<<(Cases+1)<<" assertion="<<Assertions<<"\n"; return 1;
    }
}
