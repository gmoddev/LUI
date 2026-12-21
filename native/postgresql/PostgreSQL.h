#pragma once
#include "LuiNativeServices.h"
#include "Admission.h"
#include <string>
namespace Lui::PostgreSQL {
// Optional trusted host installation, before project entry. Returns fixed codes;
// profile/password/SQL/server diagnostics never cross the log boundary.
void Install(LuiRuntime* Runtime,const std::string& ProfileFile,
    std::shared_ptr<RequestAdmission> Admission={},const std::string& ServiceName="PostgreSQL");
}
