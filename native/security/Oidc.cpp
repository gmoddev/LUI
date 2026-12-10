#include "Oidc.h"
#include "JwtValidation.h"
#include <algorithm>
#include <chrono>
#include <set>
#include <stdexcept>
#include <jwt-cpp/traits/nlohmann-json/traits.h>
#include <openssl/crypto.h>
#include <openssl/pem.h>
#include <openssl/rand.h>

namespace Lui::Security {
namespace {
using namespace Detail::Jwt;
bool Valid(const SessionBinding& B) { return Text(B.Audience) && Text(B.Device) && Text(B.Channel); }
bool Same(const SessionBinding& A,const SessionBinding& B) { return A.Audience==B.Audience && A.Device==B.Device && A.Channel==B.Channel; }
}
namespace Detail {
struct OidcState {
    mutable std::mutex Mutex;
    TimeGuard Clock;
    OidcProfile Profile;
    std::map<std::string,jwt::algorithm::rsa> Keys;
    size_t Pending=0;
    bool Valid=false, Closed=false;
    explicit OidcState(TimeSource& Source):Clock(Source) {}
};
}
OidcVerifier::OidcVerifier(TimeSource& Source, const OidcProfile& Profile):State(std::make_shared<Detail::OidcState>(Source)) {
    if(!Text(Profile.Provider) || !Text(Profile.Issuer,2048) || Profile.Issuer.rfind("https://",0)!=0 ||
       Profile.Issuer.find_first_of("?#\r\n\t ")!=std::string::npos || !Text(Profile.ClientId) || !Text(Profile.Revision,128) ||
       Profile.ExpiresAtUtcMs<=0 || Profile.ExpiresAtUtcMs>=MaximumDate*1000 || Profile.Keys.empty() || Profile.Keys.size()>8 ||
       !Profile.MaximumTokenAgeSeconds || Profile.MaximumTokenAgeSeconds>3600 ||
       !Profile.MaximumAuthenticationAgeSeconds || Profile.MaximumAuthenticationAgeSeconds>3600)return;
    try {
        for(const auto& Key:Profile.Keys) {
            if(!Text(Key.Id,128) || State->Keys.count(Key.Id))return;
            auto Public=PublicRsa(Key.PublicPem); if(!Public)return;
            State->Keys.emplace(Key.Id,jwt::algorithm::rsa(std::move(Public),EVP_sha256,"RS256"));
        }
        State->Profile=Profile; State->Valid=true;
    } catch(const std::exception&) { State->Keys.clear(); }
}
OidcVerifier::~OidcVerifier() { Close(); }
void OidcVerifier::Close() { std::lock_guard<std::mutex> Lock(State->Mutex); State->Closed=true; }
size_t OidcVerifier::GetPending() const { std::lock_guard<std::mutex> Lock(State->Mutex); return State->Pending; }
Status OidcVerifier::Begin(const SessionBinding& Binding, std::unique_ptr<OidcExchange>& Output) {
    Output.reset(); std::lock_guard<std::mutex> Lock(State->Mutex);
    if(!State->Valid || !Valid(Binding))return Status::InvalidInput;
    if(State->Closed)return Status::Denied;
    TimeSample Now; auto Result=State->Clock.Read(Now); if(Result!=Status::Ok)return Result;
    if(Now.UtcMs>=State->Profile.ExpiresAtUtcMs)return Status::Denied;
    if(State->Pending>=32)return Status::Capacity;
    auto Candidate=std::unique_ptr<OidcExchange>(new OidcExchange(State));
    Candidate->Binding=Binding;
    std::array<unsigned char,32> Nonce{};
    if(RAND_priv_bytes(Nonce.data(),static_cast<int>(Nonce.size()))!=1)return Status::CryptoUnavailable;
    const char* Hex="0123456789abcdef";
    for(unsigned char Byte:Nonce) { Candidate->Nonce+=Hex[Byte>>4]; Candidate->Nonce+=Hex[Byte&15]; }
    OPENSSL_cleanse(Nonce.data(),Nonce.size());
    const auto Remaining=std::min<int64_t>(120000,State->Profile.ExpiresAtUtcMs-Now.UtcMs);
    if(Now.ElapsedMs>UINT64_MAX-static_cast<uint64_t>(Remaining))return Status::InvalidInput;
    Candidate->End={Now.UtcMs+Remaining,Now.ElapsedMs+static_cast<uint64_t>(Remaining)};
    ++State->Pending; Candidate->SlotHeld=true; Output=std::move(Candidate); return Status::Ok;
}
OidcExchange::~OidcExchange() {
    if(SlotHeld) { std::lock_guard<std::mutex> Lock(State->Mutex); --State->Pending; }
}
Status OidcExchange::Complete(const std::string& IdToken, const SessionBinding& Expected, OidcEvidence& Output) {
    Output={}; std::lock_guard<std::mutex> Lock(State->Mutex);
    if(Consumed)return Status::Denied;
    Consumed=true; if(SlotHeld) { --State->Pending; SlotHeld=false; }
    if(State->Closed || !Same(Expected,Binding) || !TokenShape(IdToken))return Status::Denied;
    TimeSample Now; auto Result=State->Clock.Read(Now); if(Result!=Status::Ok)return Result;
    auto Current=[&] { return Now.UtcMs<End.UtcMs && Now.ElapsedMs<End.ElapsedMs && Now.UtcMs<State->Profile.ExpiresAtUtcMs; };
    if(!Current())return Status::Denied;
    try {
        const auto Decoded=jwt::decode<StrictTraits>(IdToken);
        const Json Header=Decoded.get_header_json(), Claims=Decoded.get_payload_json();
        for(const auto& Field:Header.items())if(Field.key()!="alg" && Field.key()!="kid" && Field.key()!="typ")return Status::Denied;
        if(Decoded.get_algorithm()!="RS256" || !Header.contains("kid") || !Header["kid"].is_string() ||
           (Header.contains("typ") && Header["typ"]!="JWT"))return Status::Denied;
        const auto Key=State->Keys.find(Decoded.get_key_id()); if(Key==State->Keys.end())return Status::Denied;
        int64_t Exp=0, Iat=0, Auth=0, Nbf=0;
        if(!Date(Claims,"exp",Exp) || !Date(Claims,"iat",Iat) || !Date(Claims,"auth_time",Auth) || !Date(Claims,"nbf",Nbf,false) ||
           !Claims.contains("sub") || !Claims["sub"].is_string() || !Text(Claims["sub"].get<std::string>(),255) ||
           !Claims.contains("aud") || !Claims["aud"].is_string() || Claims["aud"]!=State->Profile.ClientId ||
           (Claims.contains("azp") && Claims["azp"]!=State->Profile.ClientId))return Status::Denied;
        auto Verifier=jwt::verify<VerificationClock,StrictTraits>({State->Clock,Now});
        Verifier.allow_algorithm(Key->second).with_issuer(State->Profile.Issuer).with_audience(State->Profile.ClientId)
            .with_claim("nonce",jwt::basic_claim<StrictTraits>(Nonce));
        std::error_code Error; Verifier.verify(Decoded,Error); if(Error)return Status::Denied;
        // Library checks signature before calling our fresh clock. Add strict OIDC
        // expiry equality and this declared profile's authoritative age bounds.
        const auto EvidenceEnd=std::min({Exp,State->Profile.ExpiresAtUtcMs,
            Iat+static_cast<int64_t>(State->Profile.MaximumTokenAgeSeconds)*1000,
            Auth+static_cast<int64_t>(State->Profile.MaximumAuthenticationAgeSeconds)*1000});
        if(!Current() || Now.UtcMs>=EvidenceEnd || Iat>Now.UtcMs || Auth>Iat || Auth>Now.UtcMs || Exp<=Iat)return Status::Denied;
        Output={{State->Profile.Provider,State->Profile.Issuer,Claims["sub"].get<std::string>(),EvidenceEnd},
            Binding,State->Profile.Revision,Iat,Auth}; return Status::Ok;
    } catch(const ClockFailure&) { return Status::ClockUnavailable; }
      catch(const std::exception&) { return Status::Denied; }
}
}
