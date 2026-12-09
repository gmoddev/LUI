#include "Oidc.h"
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
using Json=nlohmann::json;
constexpr int64_t MaximumDate=4102444800LL; // Seconds, before 2100; bounded chrono conversion.
bool Text(const std::string& Value, size_t Maximum=512) {
    return !Value.empty() && Value.size()<=Maximum && Value.find('\0')==std::string::npos;
}
bool Valid(const SessionBinding& B) { return Text(B.Audience) && Text(B.Device) && Text(B.Channel); }
bool Same(const SessionBinding& A,const SessionBinding& B) { return A.Audience==B.Audience && A.Device==B.Device && A.Channel==B.Channel; }
struct StrictTraits:jwt::traits::nlohmann_json {
    static bool parse(Json& Output, std::string Input) {
        std::vector<std::set<std::string>> Keys;
        auto Check=[&](int Depth, Json::parse_event_t Event, Json& Value) {
            if(Depth>8)throw std::invalid_argument("bounded JSON");
            if(Event==Json::parse_event_t::object_start)Keys.emplace_back();
            if(Event==Json::parse_event_t::object_end)Keys.pop_back();
            if(Event==Json::parse_event_t::key && !Keys.back().insert(Value.get<std::string>()).second)
                throw std::invalid_argument("duplicate JSON key");
            return true;
        };
        Output=Json::parse(Input,Check); return Output.is_object();
    }
};
bool Date(const Json& Claims, const char* Name, int64_t& Output, bool Required=true) {
    auto Entry=Claims.find(Name);
    if(Entry==Claims.end())return !Required;
    if(!Entry->is_number_integer() || (Entry->is_number_unsigned() && Entry->get<uint64_t>()>static_cast<uint64_t>(MaximumDate)))return false;
    const auto Seconds=Entry->get<int64_t>();
    if(Seconds<=0 || Seconds>=MaximumDate)return false;
    Output=Seconds*1000; return true;
}
int NoPassword(char*,int,int,void*) { return 0; }
jwt::helper::evp_pkey_handle PublicRsa(const std::string& Pem) {
    if(!Text(Pem,16384) || Pem.find("-----BEGIN PUBLIC KEY-----")!=0)return {};
    std::unique_ptr<BIO,decltype(&BIO_free)> Input(BIO_new_mem_buf(Pem.data(),static_cast<int>(Pem.size())),BIO_free);
    if(!Input)return {};
    jwt::helper::evp_pkey_handle Key(PEM_read_bio_PUBKEY(Input.get(),nullptr,NoPassword,nullptr));
    if(!Key || EVP_PKEY_base_id(Key.get())!=EVP_PKEY_RSA)return {};
    const auto Bits=EVP_PKEY_get_bits(Key.get()); if(Bits<2048 || Bits>8192)return {};
    // PEM_read_bio_PUBKEY accepts a valid first block and leaves trailing input.
    // Refuse additional blocks/material instead of retaining accidental secrets.
    char Rest[128]; int Count=0;
    while((Count=BIO_read(Input.get(),Rest,sizeof(Rest)))>0) {
        for(int Index=0;Index<Count;++Index)
            if(Rest[Index]!=' ' && Rest[Index]!='\t' && Rest[Index]!='\r' && Rest[Index]!='\n')return {};
    }
    return Key;
}
struct ClockFailure {};
struct VerificationClock {
    Detail::TimeGuard& Clock; TimeSample& Last;
    jwt::date now() const {
        if(Clock.Read(Last)!=Status::Ok || Last.UtcMs>=MaximumDate*1000)throw ClockFailure{};
        return jwt::date(std::chrono::duration_cast<jwt::date::duration>(std::chrono::milliseconds(Last.UtcMs)));
    }
};
bool TokenShape(const std::string& Value) {
    if(Value.empty() || Value.size()>32768)return false;
    size_t Parts=0, Length=0;
    for(unsigned char C:Value) {
        if(C=='.') { if(!Length || (Parts==0 && Length>2048))return false; ++Parts; Length=0; }
        else { if(!((C>='a'&&C<='z') || (C>='A'&&C<='Z') || (C>='0'&&C<='9') || C=='-' || C=='_'))return false; ++Length; }
    }
    return Parts==2 && Length>0;
}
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
