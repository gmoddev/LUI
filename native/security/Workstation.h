#pragma once
#include "LuiRuntime.h"
#include <string>
namespace Lui::Workstation {
// Optional trusted headless-host installation before application startup.
// The captured profile provisions synthetic/approved roots and credential refs;
// no workstation JSON or Luau caller can install identity/time/peer facts.
LUI_API void Install(LuiRuntime* Runtime,const std::string& ProfileFile);
}
