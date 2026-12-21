#pragma once
#include "Sessions.h"
#include <memory>
#include <string>
typedef struct ssl_st SSL;

namespace Lui::Security {
namespace Detail { struct PeerTrustState; }
// Native evidence extracted from an actual completed server-side TLS handshake.
// No serialized/device-string constructor. A peer credential is not hardware or
// active-human attestation. The transport owner must keep SSL alive and serialized.
class TlsPeer {
public:
    TlsPeer(const TlsPeer&)=delete;
    TlsPeer& operator=(const TlsPeer&)=delete;
    const std::string& GetCertificateThumbprint() const { return CertificateThumbprint; }
    const std::string& GetChannelBinding() const { return ChannelBinding; }
private:
    friend class PeerTrust;
    friend class AccessTokenOwner;
    TlsPeer()=default;
    std::string CertificateThumbprint, ChannelBinding;
    std::shared_ptr<SSL> Transport;
};
class PeerTrust {
public:
    // Dedicated CA+current CRL, bounded PEM input. No system-root fallback.
    // Source outlives trust and operations; transport access is owner-serialized.
    PeerTrust(TimeSource& Source, const std::string& RootsPem, const std::string& CrlPem);
    ~PeerTrust();
    PeerTrust(const PeerTrust&)=delete;
    PeerTrust& operator=(const PeerTrust&)=delete;
    Status Capture(SSL* Transport, std::unique_ptr<TlsPeer>& Output);
    // Revalidates the actual peer/CRL/time and exact original TLS channel.
    Status Validate(const TlsPeer& Peer);
    // New signed CRL is checked during subsequent verification. Invalid/stale
    // input closes admission rather than retaining an apparently healthy source.
    Status ReplaceCrl(const std::string& CrlPem);
    void Close();
private:
    std::unique_ptr<Detail::PeerTrustState> State;
};
}
