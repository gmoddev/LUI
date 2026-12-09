#include "Oidc.h"
#include <iostream>
#include <nlohmann/json.hpp>
using namespace Lui::Security;
// Qualification-only stdin oracle. No production listener, auth protocol or SDK API.
struct FixtureTime:TimeSource {
    TimeSample Value{1800000000000LL,1000};
    bool Read(TimeSample& Output) noexcept override { Output=Value; return true; }
};
int main() {
    try {
        std::string Line;
        if(!std::getline(std::cin,Line) || Line.size()>32768)return 1;
        const auto First=nlohmann::json::parse(Line);
        FixtureTime Time;
        OidcProfile Profile{"synthetic-idp","https://issuer.invalid","synthetic-client","trust-1",1800000600000LL,300,300,
            {{"key-1",First.at("PublicPem").get<std::string>()}}};
        OidcVerifier Verifier(Time,Profile); std::unique_ptr<OidcExchange> Exchange;
        const SessionBinding Binding{"synthetic-center","synthetic-device","synthetic-channel"};
        if(Verifier.Begin(Binding,Exchange)!=Status::Ok)return 2;
        std::cout<<nlohmann::json{{"Nonce",Exchange->GetNonce()}}.dump()<<std::endl;
        if(!std::getline(std::cin,Line))return 0; // Owning fixture withdrew an abandoned exchange.
        if(Line.size()>65536)return 3;
        const auto Last=nlohmann::json::parse(Line);
        const auto Advance=Last.value("AdvanceMs",uint64_t{0}); if(Advance>600000)return 4;
        Time.Value.UtcMs+=static_cast<int64_t>(Advance); Time.Value.ElapsedMs+=Advance;
        OidcEvidence Evidence;
        const auto Result=Exchange->Complete(Last.at("IdToken").get<std::string>(),Binding,Evidence);
        nlohmann::json Output{{"Accepted",Result==Status::Ok}};
        if(Result==Status::Ok)Output.update({{"Provider",Evidence.Principal.Provider},{"Issuer",Evidence.Principal.Issuer},
            {"Subject",Evidence.Principal.Subject},{"TrustRevision",Evidence.TrustRevision},
            {"ExpiresAtUtcMs",Evidence.Principal.ExpiresAtUtcMs},{"AuthenticatedAtUtcMs",Evidence.AuthenticatedAtUtcMs}});
        std::cout<<Output.dump()<<std::endl; return 0;
    } catch(...) { std::cerr<<"[LUI:Identity] Qualification oracle refused\n"; return 5; }
}
