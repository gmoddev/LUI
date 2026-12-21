#include "ServiceHost.h"
#include <cstring>
#include <stdexcept>
#include <utility>
namespace Lui::Headless {
ServiceHost::ServiceHost(LuiRuntime* Value,std::function<void(const char*)> Diagnostics):Runtime(Value),Report(std::move(Diagnostics)) {
    if (!Lui_RegisterHostMethod(Runtime,"ServiceHost","Ready","() -> boolean",Ready,this) ||
        !Lui_RegisterHostMethod(Runtime,"ServiceHost","Stop","() -> boolean",Stop,this) ||
        !Lui_RegisterHostMethod(Runtime,"ServiceHost","GetState","() -> string",GetState,this) ||
        !Lui_RegisterHostSignal(Runtime,"ServiceHost","Stopping","Signal<string>"))
        throw std::runtime_error("ServiceUnavailable");
}
int ServiceHost::Ready(void* Context,const LuiValueV1*,uint32_t Count,LuiValueV1* Result) {
    if (Count) return 0;
    auto& Value=*static_cast<ServiceHost*>(Context);
    Result->Type=LUI_VALUE_BOOLEAN;Result->Boolean=!Value.Draining && !Value.StopRequested;
    if (Result->Boolean && !Value.ReadyState) {Value.ReadyState=true;Value.Report("Ready");}
    return 1;
}
int ServiceHost::Stop(void* Context,const LuiValueV1*,uint32_t Count,LuiValueV1* Result) {
    if (Count) return 0;
    auto& Value=*static_cast<ServiceHost*>(Context);
    Value.StopRequested=true;Result->Type=LUI_VALUE_BOOLEAN;Result->Boolean=true;return 1;
}
int ServiceHost::GetState(void* Context,const LuiValueV1*,uint32_t Count,LuiValueV1* Result) {
    if (Count) return 0;
    const auto& Value=*static_cast<ServiceHost*>(Context);
    Result->Type=LUI_VALUE_STRING;Result->Text=Value.Draining?"Draining":Value.ReadyState?"Ready":"Starting";
    Result->TextLength=std::strlen(Result->Text);return 1;
}
bool ServiceHost::BeginDrain(const char* Reason) {
    if (Draining) return true;
    Draining=true;Report("Draining");
    LuiValueV1 Argument{};Argument.StructSize=sizeof(Argument);Argument.Type=LUI_VALUE_STRING;Argument.Text=Reason;Argument.TextLength=std::strlen(Reason);
    return Lui_EmitHostSignal(Runtime,"ServiceHost","Stopping",&Argument,1)!=0;
}
}
