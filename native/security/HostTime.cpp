#include "HostTime.h"
#if defined(__linux__)
#include <sys/timex.h>
#endif

namespace Lui::Security {
bool HostTimeSource::Read(TimeSample& Output) noexcept {
    Output={}; std::lock_guard<std::mutex> Lock(Mutex); Last={};
    if(ErrorBudgetUs<1 || ErrorBudgetUs>5000000)return false;
#if defined(__linux__)
    timex Value{}; // modes=0: observation only; never adjusts the clock.
    Last.State=adjtimex(&Value); Last.Status=Value.status;
    Last.MaximumErrorUs=Value.maxerror; Last.EstimatedErrorUs=Value.esterror;
    if(Last.State!=TIME_OK || (Value.status&(STA_UNSYNC|STA_CLOCKERR)) ||
       Value.maxerror<0 || Value.esterror<0 || Value.maxerror>ErrorBudgetUs || Value.esterror>ErrorBudgetUs)return false;
    return ReadSystemTime(Output);
#else
    return false;
#endif
}
HostTimeObservation HostTimeSource::GetObservation() const {
    std::lock_guard<std::mutex> Lock(Mutex); return Last;
}
}
