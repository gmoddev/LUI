#include "Application.hpp"

#include <cstdio>
#include <string>

static int Check(bool Condition, const char* Message) {
    if (!Condition) std::fprintf(stderr, "[LUI:SandboxTest] %s\n", Message);
    return Condition ? 0 : 1;
}

int main() {
    int Failures = 0;
    {
        lui::Application App;
        App.Service("Secret").Function("Value", [] { return 42; });
        LuiSandboxLimitsV1 Limits{sizeof(Limits), LUI_EXTENSION_ABI_VERSION, 1024 * 1024, 1000};
        Failures += Check(Lui_ConfigureSandbox(App.NativeRuntime(), &Limits) == 1,
            "valid sandbox configuration failed");
        Failures += Check(Lui_ConfigureSandbox(App.NativeRuntime(), &Limits) == 0,
            "sandbox configured twice");
        try {
            App.RunSource("assert(not app:GetService('PlatformService'):Supports('HostServices'))\n"
                "local Ok, Error = pcall(function() app:GetService('Secret') end)\n"
                "assert(not Ok and string.find(Error, '[LUI:Capabilities] HostServicesRequired', 1, true))", "SandboxDenied");
        } catch (const std::exception& Error) {
            Failures += Check(false, Error.what());
        }
        Failures += Check(Lui_RunScript(App.NativeRuntime(), "while true do end", "InfiniteLoop") == 0 &&
            std::string(Lui_GetLastError(App.NativeRuntime())).find("execution limit") != std::string::npos,
            "infinite loop exceeded execution limit without stopping");
        Failures += Check(Lui_RunScript(App.NativeRuntime(),
            "local X = string.rep('x', 2 * 1024 * 1024)", "MemoryLimit") == 0,
            "VM allocation exceeded memory limit");
        Failures += Check(Lui_RunScript(App.NativeRuntime(), "assert(2 + 2 == 4)", "AfterLimits") == 1,
            "runtime unusable after sandbox rejection");
        Failures += Check(Lui_RunScript(App.NativeRuntime(),
            "local B = Instance.new('TextButton')\n"
            "B.Activated:Connect(function() while true do end end)\n"
            "Button = B", "EventLimitSetup") == 1, "event limit setup failed");
        Failures += Check(Lui_Activate(App.NativeRuntime(), 1) == 1 &&
            std::string(Lui_GetLastError(App.NativeRuntime())).find("execution limit") != std::string::npos,
            "signal callback bypassed execution limit");
    }
    {
        lui::Application App;
        App.Service("Allowed").Function("Value", [] { return 7; });
        LuiCapabilityDeclarationV1 Grant{sizeof(Grant), LUI_EXTENSION_ABI_VERSION,
            LUI_CAPABILITY_HOST_SERVICES};
        LuiSandboxLimitsV1 Limits{sizeof(Limits), LUI_EXTENSION_ABI_VERSION, 2 * 1024 * 1024, 1000};
        Failures += Check(Lui_DeclareCapabilities(App.NativeRuntime(), &Grant) == 1 &&
            Lui_ConfigureSandbox(App.NativeRuntime(), &Limits) == 1,
            "sandbox host service grant failed");
        Failures += Check(Lui_RunScript(App.NativeRuntime(),
            "assert(app:GetService('PlatformService'):Supports('HostServices'))\n"
            "assert(app:GetService('Allowed'):Value() == 7)", "AllowedService") == 1,
            Lui_GetLastError(App.NativeRuntime()));
    }
    {
        lui::Application App;
        int Samples=0,MaximumDepth=0;
        App.Service("TaskEnvironmentProbe").Function("Sample",[&](int Count,int Depth) {
            Samples=Count;if(Depth>MaximumDepth)MaximumDepth=Depth;
        });
        LuiCapabilityDeclarationV1 Grant{sizeof(Grant),LUI_EXTENSION_ABI_VERSION,LUI_CAPABILITY_HOST_SERVICES};
        LuiSandboxLimitsV1 Limits{sizeof(Limits),LUI_EXTENSION_ABI_VERSION,16*1024*1024,100000};
        Failures+=Check(Lui_DeclareCapabilities(App.NativeRuntime(),&Grant) && Lui_ConfigureSandbox(App.NativeRuntime(),&Limits),"task environment configuration failed");
        Failures+=Check(Lui_RunScript(App.NativeRuntime(),
            "local Probe=app:GetService('TaskEnvironmentProbe');local Count=0;local Captured='lexical-value'\n"
            "local function Step()\n"
            " Count+=1;assert(Captured=='lexical-value')\n"
            " local Env=getfenv(0);local Depth=0\n"
            " while Depth<256 do local Meta=getmetatable(Env);if type(Meta)~='table' or type(Meta.__index)~='table' then break end;Env=Meta.__index;Depth+=1 end\n"
            " Probe:Sample(Count,Depth)\n"
            " if Count<128 then if Count%2==0 then task.delay(0,Step) else task.defer(Step) end end\n"
            "end\n task.defer(Step)","RecursiveTaskEnvironments"),"task environment entry failed");
        for(int Index=0;Index<256 && Samples<128;++Index)Lui_Pump(App.NativeRuntime());
        Failures+=Check(Samples==128 && MaximumDepth<=2,"recursive tasks retained parent sandbox environments");
    }
    if (!Failures) std::puts("[LUI:SandboxTest] VM quotas, host grants and bounded task environments passed");
    return Failures ? 1 : 0;
}
