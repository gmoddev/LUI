#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include "SessionTime.h"

namespace Lui::Security {
namespace Detail { struct AuthorityState; }
class AuthorityGate;
class AuthorityChange {
public:
    ~AuthorityChange();
    AuthorityChange(const AuthorityChange&)=delete;
    AuthorityChange& operator=(const AuthorityChange&)=delete;
private:
    friend class AuthorityGate;
    explicit AuthorityChange(std::shared_ptr<Detail::AuthorityState> State):State(std::move(State)) {}
    std::shared_ptr<Detail::AuthorityState> State;
    uint64_t Id=0;
};
class OutputLease {
public:
    OutputLease(const OutputLease&)=delete;
    OutputLease& operator=(const OutputLease&)=delete;
private:
    friend class AuthorityGate;
    explicit OutputLease(std::shared_ptr<Detail::AuthorityState> State):State(std::move(State)) {}
    std::shared_ptr<Detail::AuthorityState> State;
    uint64_t Epoch=0;
    bool Consumed=false;
};
// Single-authoritative-writer synchronization, not an application policy engine.
// No epoch or admission flag is accepted from serialized input.
class AuthorityGate {
public:
    AuthorityGate();
    ~AuthorityGate();
    AuthorityGate(const AuthorityGate&)=delete;
    AuthorityGate& operator=(const AuthorityGate&)=delete;
    Status Capture(std::unique_ptr<OutputLease>& Output);
    Status CaptureForChange(AuthorityChange& Change,std::unique_ptr<OutputLease>& Output);
    // Invalidate/block BEFORE DB work. Uncertain outcome leaves this unresolved.
    Status BeginChange(std::unique_ptr<AuthorityChange>& Output);
    // Trusted owner calls only after outcome reconciliation/current authority is
    // established. Old output never revives, even after a successful rollback.
    Status CompleteChange(AuthorityChange& Change);
    // Native-only critical section: the installed transport performs its actual
    // bounded write here, after checking fresh session/source/cancellation. A
    // boolean callback/scheduled future write is not transport qualification.
    Status Admit(OutputLease& Lease, const std::function<void()>& Admission);
    void Synchronize(const std::function<void()>& Mutation);
    void Close();
private:
    std::shared_ptr<Detail::AuthorityState> State;
};
}
