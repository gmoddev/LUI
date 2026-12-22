#pragma once
#include "Luau/Location.h"
#include <string>
#include <vector>
namespace Luau { class AstStatBlock; class AstExprCall; class AstExprConstantString; }
namespace Lui::Project {
struct SourceIssue {
    std::string Source;
    Luau::Location Location;
    std::vector<std::string> Cycle;
};
// Shared AST classification. Resolver callers must also use Snapshot::Resolve.
bool RequireRebound(Luau::AstStatBlock* Root);
const Luau::AstExprConstantString* GetLiteralImport(const Luau::AstExprCall* Call);
}
