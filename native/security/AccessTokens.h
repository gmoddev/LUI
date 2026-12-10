#pragma once
#include "Sessions.h"
#include <memory>
#include <vector>

namespace Lui::Security {
class PeerTrust;
class TlsPeer;
// Separate trusted resource-server configuration; never an OIDC client profile.
struct AccessTokenKey { std::string Id, PublicPem; };
struct AccessTokenProfile {
    std::string Provider, Issuer, Audience, Revision;
    int64_t ExpiresAtUtcMs=0;
    uint32_t MaximumTokenAgeSeconds=300, MaximumTokenLifetimeSeconds=300;
    std::vector<AccessTokenKey> Keys;
};
struct AccessSessionSnapshot { Snapshot Session; std::string ClientId; };
namespace Detail { struct AccessTokenState; }
class AccessTokenOwner;
// Host-owned in-process reference. No public constructor, token export or wire form.
class AccessSession {
public:
    ~AccessSession();
    AccessSession(const AccessSession&)=delete;
    AccessSession& operator=(const AccessSession&)=delete;
    Status Validate(const SessionBinding& Expected, AccessSessionSnapshot& Output);
    void Revoke();
private:
    friend class AccessTokenOwner;
    explicit AccessSession(std::shared_ptr<Detail::AccessTokenState> State):State(std::move(State)) {}
    std::shared_ptr<Detail::AccessTokenState> State;
    Token Reference{};
    std::string ClientId;
    bool Active=false;
    std::shared_ptr<PeerTrust> Trust;
    std::shared_ptr<const TlsPeer> Peer;
};
// Development trusted C++ component, NOT an installed resource-server bridge.
// Time and bindings must come from qualified host producers, never client fields.
// No default system-time health, device evidence or external revocation is supplied.
class AccessTokenOwner {
public:
    // Source must outlive this owner AND every outstanding AccessSession.
    AccessTokenOwner(TimeSource& Source, const AccessTokenProfile& Profile, Limits Bounds={});
    ~AccessTokenOwner();
    AccessTokenOwner(const AccessTokenOwner&)=delete;
    AccessTokenOwner& operator=(const AccessTokenOwner&)=delete;
    Status Open(const std::string& AccessToken, const SessionBinding& HostBinding,
        uint64_t LifetimeMs, std::unique_ptr<AccessSession>& Output);
    // Separate certificate-bound profile: cnf.x5t#S256 is mandatory, and device/
    // channel come only from the actual retained verified TLS peer.
    Status OpenCertificateBound(const std::string& AccessToken, std::shared_ptr<PeerTrust> Trust,
        std::shared_ptr<const TlsPeer> Peer, uint64_t LifetimeMs, std::unique_ptr<AccessSession>& Output);
    void Close();
    Statistics GetStatistics() const;
private:
    Status OpenToken(const std::string& AccessToken, const SessionBinding& Binding, uint64_t LifetimeMs,
        std::unique_ptr<AccessSession>& Output, std::shared_ptr<PeerTrust> Trust, std::shared_ptr<const TlsPeer> Peer);
    std::shared_ptr<Detail::AccessTokenState> State;
};
}
