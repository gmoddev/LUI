#include "SessionTime.h"
#include <limits>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <time.h>
#endif

namespace Lui::Security {
bool ReadSystemTime(TimeSample& Output) noexcept {
    Output={};
#if defined(_WIN32)
    FILETIME Raw{}; GetSystemTimePreciseAsFileTime(&Raw);
    ULARGE_INTEGER Ticks{}; Ticks.LowPart=Raw.dwLowDateTime; Ticks.HighPart=Raw.dwHighDateTime;
    constexpr uint64_t Epoch=116444736000000000ULL;
    if(Ticks.QuadPart<Epoch)return false;
    Output={static_cast<int64_t>((Ticks.QuadPart-Epoch)/10000),GetTickCount64()}; return true;
#elif defined(__linux__)
    timespec Utc{}, Elapsed{};
    if(clock_gettime(CLOCK_REALTIME,&Utc) || clock_gettime(CLOCK_BOOTTIME,&Elapsed) ||
       Utc.tv_sec<0 || Elapsed.tv_sec<0 || Utc.tv_sec>(std::numeric_limits<int64_t>::max()-999)/1000 ||
       static_cast<uint64_t>(Elapsed.tv_sec)>(std::numeric_limits<uint64_t>::max()-999)/1000)return false;
    Output={static_cast<int64_t>(Utc.tv_sec)*1000+Utc.tv_nsec/1000000,
        static_cast<uint64_t>(Elapsed.tv_sec)*1000+static_cast<uint64_t>(Elapsed.tv_nsec)/1000000}; return true;
#else
    return false;
#endif
}
Status Detail::TimeGuard::Read(TimeSample& Output) {
    Output={};
    if(Faulted)return Status::ClockUnavailable;
    if(!Source.Read(Output) || Output.UtcMs<=0 ||
       (HasAnchor && (Output.UtcMs<Previous.UtcMs || Output.ElapsedMs<Previous.ElapsedMs))) {
        Faulted=true; return Status::ClockUnavailable;
    }
    if(HasAnchor) {
        const auto UtcDelta=static_cast<uint64_t>(Output.UtcMs-Anchor.UtcMs);
        const auto ElapsedDelta=Output.ElapsedMs-Anchor.ElapsedMs;
        const auto Difference=UtcDelta>ElapsedDelta?UtcDelta-ElapsedDelta:ElapsedDelta-UtcDelta;
        if(Difference>DriftMs) { Faulted=true; return Status::ClockUnavailable; }
    } else { Anchor=Output; HasAnchor=true; }
    Previous=Output; return Status::Ok;
}
}
