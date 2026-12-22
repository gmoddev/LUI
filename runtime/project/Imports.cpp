#include "Project.h"
#include "Files.h"
#include "Imports.h"
#include "Luau/Parser.h"
#include <algorithm>
#include <cstring>

namespace Lui::Project {
using namespace Internal;
namespace {
bool IsRequire(Luau::AstExpr* Expression) {
    auto* Global = Expression->as<Luau::AstExprGlobal>();
    return Global && std::strcmp(Global->name.value, "require") == 0;
}
bool IsRequireWrite(Luau::AstExpr* Expression) {
    if (IsRequire(Expression)) return true;
    auto IsGlobals = [](Luau::AstExpr* Value) {
        auto* Global = Value->as<Luau::AstExprGlobal>();
        return Global && std::strcmp(Global->name.value, "_G") == 0;
    };
    if (auto* Field = Expression->as<Luau::AstExprIndexName>())
        return IsGlobals(Field->expr) && std::strcmp(Field->index.value, "require") == 0;
    if (auto* Field = Expression->as<Luau::AstExprIndexExpr>())
        if (auto* Key = Field->index->as<Luau::AstExprConstantString>())
            return IsGlobals(Field->expr) && std::string_view(Key->value.data, Key->value.size) == "require";
    return false;
}
struct Writes : Luau::AstVisitor {
    bool Rebound = false;
    bool visit(Luau::AstStatAssign* Node) override {
        for (auto* Variable : Node->vars) Rebound |= IsRequireWrite(Variable);
        return true;
    }
    bool visit(Luau::AstStatFunction* Node) override { Rebound |= IsRequireWrite(Node->name); return true; }
    bool visit(Luau::AstStatCompoundAssign* Node) override { Rebound |= IsRequireWrite(Node->var); return true; }
};
using ImportEdges = std::map<std::string, Luau::Location>;
using ImportGraph = std::map<std::string, ImportEdges>;

struct Imports : Luau::AstVisitor {
    Imports(const Snapshot& Sources, const std::string& Importer, ImportEdges& Edges)
        : Sources(Sources), Importer(Importer), Edges(Edges) {}
    const Snapshot& Sources;
    const std::string& Importer;
    ImportEdges& Edges;
    std::string Error;
    Luau::Location ErrorLocation;
    bool visit(Luau::AstExprCall* Node) override {
        if (auto* Literal = GetLiteralImport(Node)) {
            std::string Issue;
            auto* Source = Sources.Resolve(Importer, std::string_view(Literal->value.data, Literal->value.size), Issue);
            if (Source) Edges.try_emplace(Source->Id, Literal->location);
            else if (Error.empty()) {
                Error = std::move(Issue);
                ErrorLocation = Literal->location;
            }
        }
        return true;
    }
};
void Visit(const std::string& Id, const ImportGraph& Graph, std::map<std::string, int>& States,
    std::vector<std::string>& Stack, SourceIssue* Issue) {
    if (States[Id] == 2) return;
    States[Id] = 1;
    Stack.push_back(Id);
    for (const auto& [Next, Location] : Graph.at(Id)) {
        if (States[Next] == 1) {
            if (Issue) {
                Issue->Source = Id;
                Issue->Location = Location;
                Issue->Cycle.assign(std::find(Stack.begin(), Stack.end(), Next), Stack.end());
                Issue->Cycle.push_back(Next);
            }
            Fail("Cycle");
        }
        Visit(Next, Graph, States, Stack, Issue);
    }
    Stack.pop_back();
    States[Id] = 2;
}
}
bool RequireRebound(Luau::AstStatBlock* Root) {
    Writes Assignments; if (Root) Root->visit(&Assignments); return Assignments.Rebound;
}
const Luau::AstExprConstantString* GetLiteralImport(const Luau::AstExprCall* Call) {
    if (!Call || !IsRequire(Call->func) || Call->self || Call->args.size != 1) return nullptr;
    return Call->args.data[0]->as<Luau::AstExprConstantString>();
}
bool ValidateImports(const Snapshot& Sources, const Options& Settings, std::string& Error, SourceIssue* Issue) {
    Error.clear();
    if (Issue) *Issue = {};
    try {
        ImportGraph Graph;
        std::string FirstError;
        SourceIssue FirstIssue;
        for (const auto& Pair : Sources.GetSources()) {
            if (Settings.Canceled && Settings.Canceled()) Fail("Canceled");
            Luau::Allocator Allocator; Luau::AstNameTable Names(Allocator);
            auto Parsed = Luau::Parser::parse(Pair.second.Bytes.data(), Pair.second.Bytes.size(), Names, Allocator);
            auto& Edges = Graph[Pair.first];
            if (!Parsed.root || !Parsed.errors.empty()) {
                if (FirstError.empty()) {
                    FirstError = "[LUI:Project] CompileFailed";
                    if (Issue && !Parsed.errors.empty()) FirstIssue = {Pair.first, Parsed.errors.front().getLocation(), {}};
                }
                continue;
            }
            // A source which rebinds global require needs runtime resolution;
            // local/function-parameter shadowing is already explicit in the AST.
            if (!RequireRebound(Parsed.root)) {
                Imports Visitor(Sources, Pair.first, Edges); Parsed.root->visit(&Visitor);
                if (FirstError.empty() && !Visitor.Error.empty()) {
                    FirstError = std::move(Visitor.Error);
                    if (Issue) FirstIssue = {Pair.first, Visitor.ErrorLocation, {}};
                }
            }
        }
        std::map<std::string,int> States;
        std::vector<std::string> Stack;
        for (const auto& Pair : Graph) Visit(Pair.first, Graph, States, Stack, Issue);
        if (Settings.Canceled && Settings.Canceled()) Fail("Canceled");
        if (!FirstError.empty()) {
            Error = std::move(FirstError);
            if (Issue) *Issue = std::move(FirstIssue);
            return false;
        }
        return true;
    } catch (const Failure& Reason) { Error = "[LUI:Project] " + std::string(Reason.what()); }
    catch (const std::bad_alloc&) { Error = "[LUI:Project] LimitExceeded"; }
    catch (...) { Error = "[LUI:Project] CompileFailed"; }
    return false;
}
}
