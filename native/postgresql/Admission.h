#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace Lui::PostgreSQL {
// Optional trusted native composition. No serialized principal/time/permission
// flags and no change to the existing provider wire protocol. An absent hook
// retains legacy host behavior; the verified foreground profile REQUIRES it.
struct RequestAdmission {
    using Permit=std::shared_ptr<void>;
    // Optional captured host endpoint constraint, before provider registration.
    std::function<bool(const std::string&)> ValidateAddress;
    std::function<Permit()> Capture;
    std::function<bool(const Permit&,const std::atomic<bool>&,bool)> Check;
    // Execute actual nonblocking libpq send/flush inside native invalidation
    // serialization; scheduling a later send here is forbidden.
    std::function<bool(const Permit&,const std::function<int()>&,int&)> Admit;
    std::function<void(const Permit&,bool)> Transaction;
};
}
