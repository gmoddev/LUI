#pragma once
// Private shared parsing/key/time guards. Token-kind policy stays in each adapter.
#include "SessionTime.h"
#include <chrono>
#include <memory>
#include <set>
#include <stdexcept>
#include <vector>
#include <jwt-cpp/traits/nlohmann-json/traits.h>
#include <openssl/pem.h>

namespace Lui::Security::Detail::Jwt {
using Json=nlohmann::json;
constexpr int64_t MaximumDate=4102444800LL;
inline bool Text(const std::string& Value, size_t Maximum=512) {
    return !Value.empty() && Value.size()<=Maximum && Value.find('\0')==std::string::npos;
}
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
inline bool Date(const Json& Claims, const char* Name, int64_t& Output, bool Required=true) {
    auto Entry=Claims.find(Name);
    if(Entry==Claims.end())return !Required;
    if(!Entry->is_number_integer() || (Entry->is_number_unsigned() && Entry->get<uint64_t>()>static_cast<uint64_t>(MaximumDate)))return false;
    const auto Seconds=Entry->get<int64_t>();
    if(Seconds<=0 || Seconds>=MaximumDate)return false;
    Output=Seconds*1000; return true;
}
inline int NoPassword(char*,int,int,void*) { return 0; }
inline jwt::helper::evp_pkey_handle PublicRsa(const std::string& Pem) {
    if(!Text(Pem,16384) || Pem.find("-----BEGIN PUBLIC KEY-----")!=0)return {};
    std::unique_ptr<BIO,decltype(&BIO_free)> Input(BIO_new_mem_buf(Pem.data(),static_cast<int>(Pem.size())),BIO_free);
    if(!Input)return {};
    jwt::helper::evp_pkey_handle Key(PEM_read_bio_PUBKEY(Input.get(),nullptr,NoPassword,nullptr));
    if(!Key || EVP_PKEY_base_id(Key.get())!=EVP_PKEY_RSA)return {};
    const auto Bits=EVP_PKEY_get_bits(Key.get()); if(Bits<2048 || Bits>8192)return {};
    char Rest[128]; int Count=0;
    while((Count=BIO_read(Input.get(),Rest,sizeof(Rest)))>0) {
        for(int Index=0;Index<Count;++Index)
            if(Rest[Index]!=' ' && Rest[Index]!='\t' && Rest[Index]!='\r' && Rest[Index]!='\n')return {};
    }
    return Key;
}
struct ClockFailure {};
struct VerificationClock {
    TimeGuard& Clock; TimeSample& Last;
    jwt::date now() const {
        if(Clock.Read(Last)!=Status::Ok || Last.UtcMs>=MaximumDate*1000)throw ClockFailure{};
        return jwt::date(std::chrono::duration_cast<jwt::date::duration>(std::chrono::milliseconds(Last.UtcMs)));
    }
};
inline bool TokenShape(const std::string& Value) {
    if(Value.empty() || Value.size()>32768)return false;
    size_t Parts=0, Length=0;
    for(unsigned char C:Value) {
        if(C=='.') { if(!Length || (Parts==0 && Length>2048))return false; ++Parts; Length=0; }
        else { if(!((C>='a'&&C<='z') || (C>='A'&&C<='Z') || (C>='0'&&C<='9') || C=='-' || C=='_'))return false; ++Length; }
    }
    return Parts==2 && Length>0;
}
}
