#pragma once
#include "Sessions.h"
#include <memory>
#include <vector>

namespace Lui::Security {
struct OidcSigningKey { std::string Id, PublicPem; };
// Trusted host configuration. No token-selected discovery URL or key material.
struct OidcProfile {
    std::string Provider, Issuer, ClientId, Revision;
    int64_t ExpiresAtUtcMs=0;
    uint32_t MaximumTokenAgeSeconds=300, MaximumAuthenticationAgeSeconds=300;
    std::vector<OidcSigningKey> Keys;
};
struct OidcEvidence {
    Identity Principal;
    SessionBinding Binding;
    std::string TrustRevision;
    int64_t IssuedAtUtcMs=0, AuthenticatedAtUtcMs=0;
};
namespace Detail { struct OidcState; }
class OidcExchange {
public:
    ~OidcExchange();
    OidcExchange(const OidcExchange&)=delete;
    OidcExchange& operator=(const OidcExchange&)=delete;
    const std::string& GetNonce() const { return Nonce; }
    // Single attempt, including rejection; trusted host only. An ID token is not
    // an API bearer or authorization. No secrets/claims appear in diagnostics.
    Status Complete(const std::string& IdToken, const SessionBinding& Expected, OidcEvidence& Output);
private:
    friend class OidcVerifier;
    explicit OidcExchange(std::shared_ptr<Detail::OidcState> State):State(std::move(State)) {}
    std::shared_ptr<Detail::OidcState> State;
    SessionBinding Binding;
    std::string Nonce;
    TimeSample End{};
    bool SlotHeld=false, Consumed=false;
};
class OidcVerifier {
public:
    // Time source outlives verifier AND outstanding exchange objects.
    OidcVerifier(TimeSource& Source, const OidcProfile& Profile);
    ~OidcVerifier();
    OidcVerifier(const OidcVerifier&)=delete;
    OidcVerifier& operator=(const OidcVerifier&)=delete;
    Status Begin(const SessionBinding& Binding, std::unique_ptr<OidcExchange>& Output);
    // Terminal for this immutable trust revision, including outstanding exchanges.
    void Close();
    size_t GetPending() const;
private:
    std::shared_ptr<Detail::OidcState> State;
};
}
