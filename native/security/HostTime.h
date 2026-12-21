#pragma once
#include "SessionTime.h"
#include <mutex>

namespace Lui::Security {
struct HostTimeObservation {
    int State=-1, Status=0;
    int64_t MaximumErrorUs=0, EstimatedErrorUs=0;
};
// Linux profile: actual read-only kernel synchronization/error evidence plus
// UTC/CLOCK_BOOTTIME. This does not authenticate the configured NTP source.
// Unsupported/unsynchronized/unavailable clocks fail; there is no healthy flag.
class HostTimeSource final:public TimeSource {
public:
    explicit HostTimeSource(int64_t MaximumErrorUs=1000000):ErrorBudgetUs(MaximumErrorUs) {}
    bool Read(TimeSample& Output) noexcept override;
    HostTimeObservation GetObservation() const;
private:
    mutable std::mutex Mutex;
    int64_t ErrorBudgetUs;
    HostTimeObservation Last;
};
}
