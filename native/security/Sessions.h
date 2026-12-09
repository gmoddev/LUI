#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>

// Development, trusted C++ host boundary. Not a Luau service, verifier, bearer
// protocol or application permission engine. See docs/IDENTITY-SESSIONS.md.
namespace Lui::Security {
using Token = std::array<unsigned char,32>;
enum class Status { Ok, InvalidInput, Denied, Capacity, ClockUnavailable, CryptoUnavailable };
struct TimeSample { int64_t UtcMs=0; uint64_t ElapsedMs=0; };
class TimeSource {
public:
    virtual ~TimeSource() = default;
    // Fresh, bounded, noninteractive; false when required time health is unknown.
    // ElapsedMs must include suspend. Source must outlive its SessionStore.
    virtual bool Read(TimeSample& Output) noexcept = 0;
};
// OS observation only: does not establish synchronization/accuracy/time health.
bool ReadSystemTime(TimeSample& Output) noexcept;

struct Identity {
    std::string Provider, Issuer, Subject;
    int64_t ExpiresAtUtcMs=0;
};
struct SessionBinding { std::string Audience, Device, Channel; };
struct HandleBinding { std::string Purpose, Resource, Revision; };
struct Snapshot { Identity Principal; SessionBinding Binding; int64_t ExpiresAtUtcMs=0; };
struct Limits {
    size_t Sessions=256, Handles=1024;
    uint64_t LifetimeMs=3600000, ClockDriftMs=1000;
};
struct Statistics { size_t Sessions=0, Handles=0; bool ClockFaulted=false; };

class SessionStore {
public:
    explicit SessionStore(TimeSource& Source, Limits Bounds={});
    SessionStore(const SessionStore&)=delete;
    SessionStore& operator=(const SessionStore&)=delete;
    // Host calls only AFTER maintained protocol verification and accepted device/
    // channel binding. No boolean/table supplied by a client can establish this.
    Status Create(const Identity& Principal, const SessionBinding& Binding, uint64_t LifetimeMs, Token& Output);
    Status Validate(const Token& Session, const SessionBinding& Expected, Snapshot& Output);
    Status IssueHandle(const Token& Session, const SessionBinding& Expected,
        const HandleBinding& Binding, uint64_t LifetimeMs, Token& Output);
    Status ResolveHandle(const Token& Handle, const Token& Session,
        const SessionBinding& Expected, const HandleBinding& Binding, Snapshot& Output);
    // Serialized with validations; invalidates all child handles before returning.
    Status Revoke(const Token& Session);
    void RevokeIdentity(const std::string& Provider, const std::string& Issuer, const std::string& Subject);
    void Clear();
    Statistics GetStatistics() const;
private:
    struct Deadline { int64_t UtcMs; uint64_t ElapsedMs; };
    struct SessionRecord { Snapshot Value; Deadline End; };
    struct HandleRecord { Token Session; HandleBinding Binding; Deadline End; };
    TimeSource& Source;
    Limits Bounds;
    bool ValidLimits=false, ClockFaulted=false, HasAnchor=false;
    TimeSample Anchor{}, Previous{};
    mutable std::mutex Mutex;
    // SHA-256 digests only; bearer bytes are not retained in the registry.
    std::map<Token,SessionRecord> Sessions;
    std::map<Token,HandleRecord> Handles;
    Status Now(TimeSample& Output);
    void Prune(const TimeSample& Now);
    void Remove(const Token& Digest);
    bool End(const TimeSample& Now, uint64_t LifetimeMs, int64_t IdentityExpiry, Deadline& Output) const;
    bool Expired(const Deadline& End, const TimeSample& Now) const;
    Status Find(const Token& Session, const SessionBinding& Expected, const TimeSample& Now,
        Token& Digest, SessionRecord*& Output);
    Status Allocate(Token& Output, Token& Digest);
};
}
