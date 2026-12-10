#include "AccessTokens.h"
#include <atomic>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <type_traits>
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
        ++Reads; if(Reads==AdvanceAt)Advance(AdvanceMs);
        Output=Value; return Available && Reads!=FailAt;
    }
    void Advance(uint64_t Ms) { Value.UtcMs+=static_cast<int64_t>(Ms); Value.ElapsedMs+=Ms; }
};
const SessionBinding Recipient{"https://resource.invalid","synthetic-device","synthetic-channel"};
struct KeyPair {
    jwt::helper::evp_pkey_handle Key;
    std::string Public;
    KeyPair():Key(EVP_RSA_gen(2048)) {
        Check(bool(Key)); std::unique_ptr<BIO,decltype(&BIO_free)> Output(BIO_new(BIO_s_mem()),BIO_free);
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
        const auto Data=Encode(Header)+"."+Encode(Payload); std::error_code Error;
        const auto Signature=jwt::algorithm::rsa(Key,EVP_sha256,"RS256").sign(Data,Error);
        Check(!Error); return Data+"."+Encode(Signature);
    }
};
AccessTokenProfile Profile(const KeyPair& Key) {
    return {"synthetic-idp","https://issuer.invalid",Recipient.Audience,"trust-1",1800000600000LL,300,300,{{"key-1",Key.Public}}};
}
Json Header() { return {{"alg","RS256"},{"kid","key-1"},{"typ","at+jwt"}}; }
Json Claims() {
    return {{"iss","https://issuer.invalid"},{"sub","synthetic-subject"},{"aud",Recipient.Audience},
        {"client_id","synthetic-client"},{"jti","synthetic-token-id"},{"exp",1800000300LL},{"iat",1800000000LL}};
}
bool Empty(const AccessSessionSnapshot& Value) { return Value.Session.Principal.Subject.empty() && Value.ClientId.empty(); }
void Run(const char* Name,const std::function<void()>& Body) { Body(); ++Cases; std::cout<<"[LUI:AccessTokens] Passed "<<Name<<"\n"; }
}
int main() {
    static_assert(!std::is_default_constructible_v<AccessSession>);
    static_assert(!std::is_copy_constructible_v<AccessSession>);
    try {
        KeyPair Key, Other;
        Run("real access signature to private session reference and cleanup",[&] {
            ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
            Check(Owner.Open(Key.Sign(Header(),Claims()),Recipient,1000,Session)); Check(bool(Session));
            AccessSessionSnapshot Value; Check(Session->Validate(Recipient,Value));
            Check(Value.Session.Principal.Subject=="synthetic-subject" && Value.ClientId=="synthetic-client");
            Check(Value.Session.ExpiresAtUtcMs==Time.Value.UtcMs+1000); Check(Owner.GetStatistics().Sessions==1);
            Session.reset(); Check(Owner.GetStatistics().Sessions==0 && Owner.GetStatistics().Handles==0);
        });
        Run("explicit access media types and bounded audience arrays",[&] {
            for(const auto& Type:std::vector<std::string>{"at+jwt","application/at+jwt","at+JWT"}) {
                ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
                auto H=Header(); H["typ"]=Type; auto C=Claims(); C["aud"]=Json::array({"other-resource",Recipient.Audience});
                Check(Owner.Open(Key.Sign(H,C),Recipient,1000,Session));
            }
        });
        Run("ID token and other token-kind substitution denial",[&] {
            for(unsigned Mode=0;Mode<6;++Mode) {
                ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
                auto H=Header(); auto C=Claims(); C["nonce"]="synthetic-id-nonce"; C["auth_time"]=1800000000LL;
                if(Mode==0)H["typ"]="JWT";
                if(Mode==1)H.erase("typ");
                if(Mode==2)H["typ"]="refresh+jwt";
                if(Mode==3)H["typ"]="at+jwt; charset=UTF-8";
                if(Mode==4)C["aud"]="desktop-client";
                if(Mode==5)C["cnf"]=Json{{"jkt","unqualified-proof"}};
                Check(Owner.Open(Key.Sign(H,C),Recipient,1000,Session),Status::Denied); Check(!Session);
            }
        });
        Run("wrong issuer audience signature algorithm and trusted key",[&] {
            for(unsigned Mode=0;Mode<8;++Mode) {
                ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
                auto H=Header(); auto C=Claims(); std::string Jwt;
                if(Mode==0)C["iss"]="https://other.invalid";
                if(Mode==1)C["aud"]="other";
                if(Mode==2)H["kid"]="unknown";
                if(Mode==3)H["jku"]="https://untrusted.invalid";
                if(Mode==4)H["crit"]=Json::array({"custom"});
                if(Mode==5)H.erase("kid");
                if(Mode==6)Jwt=Other.Sign(H,C);
                if(Mode==7) {
                    auto Builder=jwt::create<jwt::traits::nlohmann_json>();
                    for(const auto& Item:H.items())if(Item.key()!="alg")Builder.set_header_claim(Item.key(),jwt::basic_claim<jwt::traits::nlohmann_json>(Item.value()));
                    for(const auto& Item:C.items())Builder.set_payload_claim(Item.key(),jwt::basic_claim<jwt::traits::nlohmann_json>(Item.value()));
                    Jwt=Builder.sign(jwt::algorithm::hs256(Key.Public));
                }
                if(Jwt.empty())Jwt=Key.Sign(H,C);
                Check(Owner.Open(Jwt,Recipient,1000,Session),Status::Denied); Check(!Session); Check(Owner.GetStatistics().Sessions==0);
            }
        });
        Run("all RFC9068 mandatory claims required",[&] {
            for(const auto& Name:std::vector<std::string>{"iss","sub","aud","exp","iat","jti","client_id"}) {
                ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
                auto C=Claims(); C.erase(Name); Check(Owner.Open(Key.Sign(Header(),C),Recipient,1000,Session),Status::Denied); Check(!Session);
            }
        });
        Run("date and string types and integer conversion bounds",[&] {
            for(unsigned Mode=0;Mode<10;++Mode) {
                ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session; auto C=Claims();
                if(Mode==0)C["exp"]=1800000300.5;
                if(Mode==1)C["iat"]="1800000000";
                if(Mode==2)C["exp"]=UINT64_MAX;
                if(Mode==3)C["nbf"]=4102444800LL;
                if(Mode==4)C["iat"]=-1;
                if(Mode==5)C["sub"]="";
                if(Mode==6)C["client_id"]=12;
                if(Mode==7)C["jti"]="";
                if(Mode==8)C["sub"]=std::string("a\0b",3);
                if(Mode==9)C["jti"]=std::string(513,'a');
                Check(Owner.Open(Key.Sign(Header(),C),Recipient,1000,Session),Status::Denied); Check(!Session);
            }
        });
        Run("strict expiration age lifetime and not-before",[&] {
            for(unsigned Mode=0;Mode<7;++Mode) {
                ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session; auto C=Claims();
                if(Mode==0) { C["exp"]=1800000000LL; C["iat"]=1799999999LL; }
                if(Mode==1)C["iat"]=1800000001LL;
                if(Mode==2)C["nbf"]=1800000001LL;
                if(Mode==3) { C["iat"]=1799999699LL; C["exp"]=1799999999LL; }
                if(Mode==4)C["exp"]=1800000301LL;
                if(Mode==5)C["exp"]=1799999999LL;
                if(Mode==6) { C["iat"]=1799999700LL; C["exp"]=1800000001LL; }
                Check(Owner.Open(Key.Sign(Header(),C),Recipient,1000,Session),Status::Denied);
            }
        });
        Run("malformed audience arrays",[&] {
            for(const auto& Aud:std::vector<Json>{Json::array(),Json::array({Recipient.Audience,1}),Json::array({Recipient.Audience,Recipient.Audience}),Json::array({"other"}),12}) {
                ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
                auto C=Claims(); C["aud"]=Aud; Check(Owner.Open(Key.Sign(Header(),C),Recipient,1000,Session),Status::Denied);
            }
        });
        Run("duplicate keys nesting and UTF8 refusal",[&] {
            for(unsigned Mode=0;Mode<4;++Mode) {
                ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
                auto H=Header().dump(), C=Claims().dump();
                if(Mode==0)C.insert(1,"\"sub\":\"other\",");
                if(Mode==1)H.insert(1,"\"typ\":\"JWT\",");
                if(Mode==2) { auto Payload=Claims(); Json Nested=1; for(unsigned I=0;I<12;++I)Nested=Json{{"x",Nested}}; Payload["unused"]=Nested; C=Payload.dump(); }
                if(Mode==3)C.insert(1,std::string("\"x\":\"")+char(0xff)+"\",");
                Check(Owner.Open(Key.SignRaw(H,C),Recipient,1000,Session),Status::Denied); Check(!Session);
            }
        });
        Run("bounded compact encoding and no unsigned tokens",[&] {
            for(const auto& Jwt:std::vector<std::string>{std::string(32769,'a'),"a.b.","a.b.c.d","a+.b.c",".b.c"}) {
                ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
                Check(Owner.Open(Jwt,Recipient,1000,Session),Status::Denied);
            }
        });
        Run("missing host time unavailable and terminal",[&] {
            ManualTime Time; Time.Available=false; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
            auto Jwt=Key.Sign(Header(),Claims()); Check(Owner.Open(Jwt,Recipient,1000,Session),Status::ClockUnavailable); Check(!Session);
            Time.Available=true; Check(Owner.Open(Jwt,Recipient,1000,Session),Status::ClockUnavailable);
        });
        Run("post-signature expiry and clock failure",[&] {
            for(unsigned Mode=0;Mode<2;++Mode) {
                ManualTime Time; if(Mode==0) { Time.AdvanceAt=2; Time.AdvanceMs=1000; } else Time.FailAt=2;
                AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session; auto C=Claims(); C["exp"]=1800000001LL;
                Check(Owner.Open(Key.Sign(Header(),C),Recipient,1000,Session),Mode==0?Status::Denied:Status::ClockUnavailable);
                Check(!Session && Owner.GetStatistics().Sessions==0);
            }
        });
        Run("second fresh read at session creation",[&] {
            ManualTime Time; Time.AdvanceAt=3; Time.AdvanceMs=1000;
            AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session; auto C=Claims(); C["exp"]=1800000001LL;
            Check(Owner.Open(Key.Sign(Header(),C),Recipient,1000,Session),Status::InvalidInput); Check(!Session && Time.Reads==3);
        });
        Run("binding mismatch does not yield a snapshot",[&] {
            ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
            auto Bad=Recipient; Bad.Device=""; Check(Owner.Open(Key.Sign(Header(),Claims()),Bad,1000,Session),Status::Denied);
            Check(Owner.Open(Key.Sign(Header(),Claims()),Recipient,1000,Session));
            for(unsigned Mode=0;Mode<3;++Mode) {
                Bad=Recipient; if(Mode==0)Bad.Audience="other"; if(Mode==1)Bad.Device="other"; if(Mode==2)Bad.Channel="other";
                AccessSessionSnapshot Value; Value.ClientId="clear";
                Check(Session->Validate(Bad,Value),Status::Denied); Check(Empty(Value));
            }
        });
        Run("post-wait expiry and retained snapshot is no permit",[&] {
            ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> Session;
            Check(Owner.Open(Key.Sign(Header(),Claims()),Recipient,1000,Session)); AccessSessionSnapshot Old, Current;
            Check(Session->Validate(Recipient,Old)); Time.Advance(1000);
            Check(Session->Validate(Recipient,Current),Status::Denied); Check(Empty(Current));
            Check(!Old.Session.Principal.Subject.empty()); Check(Owner.GetStatistics().Sessions==0);
        });
        Run("validation clock failure clears records and cannot recover by flag",[&] {
            ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> First, Second;
            auto Jwt=Key.Sign(Header(),Claims()); Check(Owner.Open(Jwt,Recipient,1000,First)); Check(Owner.Open(Jwt,Recipient,1000,Second));
            Time.Available=false; AccessSessionSnapshot Value;
            Check(First->Validate(Recipient,Value),Status::ClockUnavailable); Check(Empty(Value));
            Check(Owner.GetStatistics().Sessions==0 && Owner.GetStatistics().ClockFaulted);
            Time.Available=true; Check(Second->Validate(Recipient,Value),Status::ClockUnavailable); Check(Empty(Value));
        });
        Run("bearer reuse is not local revoke or JWT-ID replay protection",[&] {
            ManualTime Time; AccessTokenOwner Owner(Time,Profile(Key)); std::unique_ptr<AccessSession> First, Second;
            auto Jwt=Key.Sign(Header(),Claims()); Check(Owner.Open(Jwt,Recipient,1000,First)); Check(Owner.Open(Jwt,Recipient,1000,Second));
            First->Revoke(); AccessSessionSnapshot Value; Check(Second->Validate(Recipient,Value));
            Check(Owner.GetStatistics().Sessions==1); Second.reset(); Check(Owner.GetStatistics().Sessions==0);
        });
        Run("failure clears prior output and releases capacity",[&] {
            ManualTime Time; Limits Bounds; Bounds.Sessions=1; AccessTokenOwner Owner(Time,Profile(Key),Bounds);
            std::unique_ptr<AccessSession> First, Second; auto Jwt=Key.Sign(Header(),Claims());
            Check(Owner.Open(Jwt,Recipient,1000,First)); Check(Owner.Open(Jwt,Recipient,1000,Second),Status::Capacity); Check(!Second);
            Check(Owner.Open("bad",Recipient,1000,First),Status::Denied); Check(!First && Owner.GetStatistics().Sessions==0);
            Check(Owner.Open(Jwt,Recipient,1000,Second)); Second->Revoke(); Second->Revoke(); Check(Owner.GetStatistics().Sessions==0);
        });
        Run("immutable trust and owner close invalidates outstanding references",[&] {
            ManualTime Time; auto P=Profile(Key); auto Owner=std::make_unique<AccessTokenOwner>(Time,P);
            P.Keys.clear(); P.Issuer="other"; std::unique_ptr<AccessSession> Session;
            Check(Owner->Open(Key.Sign(Header(),Claims()),Recipient,1000,Session)); Owner->Close(); Owner->Close();
            AccessSessionSnapshot Value; Check(Session->Validate(Recipient,Value),Status::Denied); Check(Empty(Value));
            Owner.reset(); Check(Session->Validate(Recipient,Value),Status::Denied); Session.reset();
        });
        Run("trust expiry and local token age bound session lifetime",[&] {
            for(unsigned Mode=0;Mode<2;++Mode) {
                ManualTime Time; auto P=Profile(Key); if(Mode==0)P.ExpiresAtUtcMs=Time.Value.UtcMs+1000; else P.MaximumTokenAgeSeconds=1;
                AccessTokenOwner Owner(Time,P); std::unique_ptr<AccessSession> Session; AccessSessionSnapshot Value;
                Check(Owner.Open(Key.Sign(Header(),Claims()),Recipient,5000,Session)); Check(Session->Validate(Recipient,Value));
                Check(Value.Session.ExpiresAtUtcMs==Time.Value.UtcMs+1000); Time.Advance(1000);
                Check(Session->Validate(Recipient,Value),Status::Denied); Check(Empty(Value));
            }
        });
        Run("invalid profiles refuse without session allocation",[&] {
            for(unsigned Mode=0;Mode<8;++Mode) {
                ManualTime Time; auto P=Profile(Key);
                if(Mode==0)P.Keys.clear(); if(Mode==1)P.Keys.push_back(P.Keys.front());
                if(Mode==2)P.Keys[0].PublicPem+="\n-----BEGIN PRIVATE KEY-----\nsynthetic-marker";
                if(Mode==3)P.Issuer="http://issuer.invalid"; if(Mode==4)P.MaximumTokenAgeSeconds=0;
                if(Mode==5)P.MaximumTokenLifetimeSeconds=3601; if(Mode==6)P.Audience=""; if(Mode==7)P.ExpiresAtUtcMs=0;
                AccessTokenOwner Owner(Time,P); std::unique_ptr<AccessSession> Session;
                Check(Owner.Open(Key.Sign(Header(),Claims()),Recipient,1000,Session),Status::InvalidInput); Check(!Session);
            }
        });
        Run("actual concurrent capacity and local revocation ordering",[&] {
            ManualTime Time; Limits Bounds; Bounds.Sessions=1; AccessTokenOwner Owner(Time,Profile(Key),Bounds); auto Jwt=Key.Sign(Header(),Claims());
            std::unique_ptr<AccessSession> First, Second; Status A{}, B{}; std::atomic<bool> Start{false};
            std::thread One([&] { while(!Start.load())std::this_thread::yield(); A=Owner.Open(Jwt,Recipient,1000,First); });
            std::thread Two([&] { while(!Start.load())std::this_thread::yield(); B=Owner.Open(Jwt,Recipient,1000,Second); });
            Start=true; One.join(); Two.join(); Check((A==Status::Ok && B==Status::Capacity)||(B==Status::Ok && A==Status::Capacity));
            auto& Session=First?First:Second; AccessSessionSnapshot Value; Status Validated{};
            Start=false; std::thread Reader([&] { while(!Start.load())std::this_thread::yield(); Validated=Session->Validate(Recipient,Value); });
            std::thread Revoker([&] { while(!Start.load())std::this_thread::yield(); Session->Revoke(); });
            Start=true; Reader.join(); Revoker.join(); Check(Validated==Status::Ok || Validated==Status::Denied);
            Check(Session->Validate(Recipient,Value),Status::Denied); Check(Empty(Value)); Check(Owner.GetStatistics().Sessions==0);
        });
        std::cout<<"[LUI:AccessTokens] Completed cases="<<Cases<<" assertions="<<Assertions<<"; synthetic host inputs, no deployed resource server\n"; return 0;
    } catch(const std::exception&) {
        std::cerr<<"[LUI:AccessTokens] Failed case="<<(Cases+1)<<" assertion="<<Assertions<<"\n"; return 1;
    }
}
