#pragma once
#include <cstdint>

namespace Lui::Security {
enum class Status { Ok, InvalidInput, Denied, Capacity, ClockUnavailable, CryptoUnavailable };
struct TimeSample { int64_t UtcMs=0; uint64_t ElapsedMs=0; };
class TimeSource {
public:
    virtual ~TimeSource() = default;
    // Fresh, bounded, noninteractive; false when required time health is unknown.
    // ElapsedMs includes suspend. Outlive consumers; serialize shared access.
    virtual bool Read(TimeSample& Output) noexcept = 0;
};
// Observation only; not proof of time synchronization/health.
bool ReadSystemTime(TimeSample& Output) noexcept;
namespace Detail {
// Call under the owning component's mutex. Shared by sessions and verification;
// it detects discontinuity, but cannot establish initial external time trust.
class TimeGuard {
public:
    explicit TimeGuard(TimeSource& Source, uint64_t DriftMs=1000):Source(Source),DriftMs(DriftMs) {}
    Status Read(TimeSample& Output);
    bool IsFaulted() const { return Faulted; }
private:
    TimeSource& Source;
    uint64_t DriftMs;
    bool Faulted=false, HasAnchor=false;
    TimeSample Anchor{}, Previous{};
};
}
}
