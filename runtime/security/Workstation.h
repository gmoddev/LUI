#pragma once
#include "LuiNativeServices.h"
#include <functional>
#include <memory>
#include <string>
struct lua_State;
namespace Lui::Tls { class Stream; }
namespace Lui::Http { struct Message; }
namespace Lui::Workstation {
struct Owner;
struct Context;
struct Output;
std::shared_ptr<Context> Capture(LuiRuntime* Runtime,std::shared_ptr<Lui::Tls::Stream> Transport,
    const Lui::Http::Message& Request);
void PushContext(lua_State* State,const std::shared_ptr<Context>& Value);
std::shared_ptr<Output> GetOutput(lua_State* State,int Index,const std::shared_ptr<Context>& Value);
void Refresh(const std::shared_ptr<Context>& Value,std::function<void(bool)> Complete);
// Writer is trusted native transport code, invoked under the authority gate.
// It must perform bounded actual TLS/socket admission, never schedule async I/O.
bool Admit(const std::shared_ptr<Context>& Value,const std::shared_ptr<Output>& Output,
    const std::function<void(size_t&,bool&,const std::function<bool()>&)>& Writer);
void Retire(const std::shared_ptr<Context>& Value);
void Stop(LuiRuntime* Runtime);
bool AllowRoute(LuiRuntime* Runtime,const std::string& Method,const std::string& Path);
bool AllowListener(LuiRuntime* Runtime,const std::string& Address,const std::string& Family,unsigned Port);
}
