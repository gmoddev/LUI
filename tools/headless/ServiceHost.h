#pragma once
#include "LuiRuntime.h"
#include <functional>

namespace Lui::Headless {
// Optional owner-thread host service. No worker calls into Luau.
class ServiceHost {
public:
    ServiceHost(LuiRuntime*, std::function<void(const char*)> Report);
    bool StopRequested=false, Draining=false;
    bool BeginDrain(const char* Reason);
private:
    LuiRuntime* Runtime;
    bool ReadyState=false;
    std::function<void(const char*)> Report;
    static int LUI_EXTENSION_CALL Ready(void*,const LuiValueV1*,uint32_t,LuiValueV1*);
    static int LUI_EXTENSION_CALL Stop(void*,const LuiValueV1*,uint32_t,LuiValueV1*);
    static int LUI_EXTENSION_CALL GetState(void*,const LuiValueV1*,uint32_t,LuiValueV1*);
};
}
