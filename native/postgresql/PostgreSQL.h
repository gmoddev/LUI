#pragma once
#include "LuiNativeServices.h"
#include <string>
namespace Lui::PostgreSQL {
// Optional trusted host installation, before project entry. Returns fixed codes;
// profile/password/SQL/server diagnostics never cross the log boundary.
void Install(LuiRuntime* Runtime,const std::string& ProfileFile);
}
