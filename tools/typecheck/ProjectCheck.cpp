#include "ProjectCheck.h"
#include "Imports.h"
#include "Files.h"
#include "Schema.h"
#include "Luau/BuiltinDefinitions.h"
#include "Luau/ConfigResolver.h"
#include "Luau/Frontend.h"
#include "Luau/Error.h"
#include "Luau/Constraint.h"
#include "Luau/ConstraintSolver.h"
#include "Luau/Parser.h"
#include "Luau/TypeInfer.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <thread>
#include <set>
#include <tuple>
#include <cstring>

namespace Lui::TypeCheck {
namespace {
using Json = nlohmann::json;
constexpr size_t MaxDiagnostics = 256, MaxMessage = 2048, MaxOutput = 1024 * 1024;
uint64_t Key(Luau::Position Value) { return (uint64_t(Value.line) << 32) | Value.column; }
struct Sites : Luau::AstVisitor {
    std::vector<const Luau::AstExprConstantString*> Imports;
    std::optional<Luau::Location> TypeFunction;
    bool visit(Luau::AstStatTypeFunction* Node) override {
        if (!TypeFunction) TypeFunction = Node->location;
        return false;
    }
    bool visit(Luau::AstExprCall* Call) override {
        if (const auto* Literal = Lui::Project::GetLiteralImport(Call)) Imports.push_back(Literal);
        return true;
    }
};
struct SourceImports {
    bool Rebound = false;
    std::optional<Luau::Location> TypeFunction, NoCheck;
    std::set<uint64_t> Sites;
};
Position Convert(const std::string& Text, Luau::Position Value) {
    size_t Offset = 0; uint32_t Line = 0;
    while (Line < Value.line && Offset < Text.size()) if (Text[Offset++] == '\n') ++Line;
    size_t End = std::min(Text.size(), Offset + Value.column); uint32_t Column = 0;
    for (size_t Index = Offset; Index < End && Text[Index] != '\n'; ++Index) {
        const auto Byte = static_cast<unsigned char>(Text[Index]);
        if ((Byte & 0xc0) != 0x80) Column += Byte >= 0xf0 ? 2 : 1;
    }
    return {Line,Column};
}
const char* ProjectCode(const std::string& Error) {
    for (const auto* Code : {"Cycle","InvalidPath","MissingModule","ForbiddenImport","EntryImportDenied","CompileFailed","Canceled","LimitExceeded"})
        if (Error == std::string("[LUI:Project] ")+Code) return Code;
    return "InvalidInput";
}
void Add(Result& Output, const Lui::Project::Snapshot& Sources, const std::string& Id,
    const char* Kind, const char* Code, std::string Message, Luau::Location Location = {}) {
    if (Output.Diagnostics.size() >= MaxDiagnostics) { Output.Truncated = true; return; }
    // Decoded Luau string literals can contain non-UTF-8 bytes. Project IPC
    // remains valid UTF-8 even when an analyzer message includes such a name.
    const auto Encoded=Json(Message).dump(-1,' ',false,Json::error_handler_t::replace);
    Message=Json::parse(Encoded).get<std::string>();
    if (Message.size() > MaxMessage) {
        size_t End = MaxMessage;
        while (End && (static_cast<unsigned char>(Message[End]) & 0xc0) == 0x80) --End;
        Message.resize(End); Output.Truncated = true;
    }
    Diagnostic Value{Id,Kind,Code,std::move(Message)};
    if (const auto* Source = Sources.GetSource(Id)) {
        Value.Start = Convert(Source->Bytes, Location.begin); Value.End = Convert(Source->Bytes, Location.end);
    }
    Output.Diagnostics.push_back(std::move(Value));
}
const char* TypeLabel(Luau::TypeId Value) {
    if (!Value) return "unknown type";
    Value = Luau::follow(Value);
    if (const auto* Type = Luau::get<Luau::PrimitiveType>(Value)) {
        switch (Type->type) {
        case Luau::PrimitiveType::NilType: return "nil";
        case Luau::PrimitiveType::Boolean: return "boolean";
        case Luau::PrimitiveType::Number: return "number";
        case Luau::PrimitiveType::Integer: return "integer";
        case Luau::PrimitiveType::String: return "string";
        case Luau::PrimitiveType::Thread: return "thread";
        case Luau::PrimitiveType::Function: return "function";
        case Luau::PrimitiveType::Table: return "table";
        case Luau::PrimitiveType::Buffer: return "buffer";
        }
    }
    if (Luau::get<Luau::FunctionType>(Value)) return "function";
    if (Luau::get<Luau::TableType>(Value)) return "table";
    if (Luau::get<Luau::ExternType>(Value)) return "host type";
    if (Luau::get<Luau::UnionType>(Value)) return "union type";
    if (Luau::get<Luau::IntersectionType>(Value)) return "intersection type";
    if (const auto* Literal = Luau::get<Luau::SingletonType>(Value))
        return Luau::get<Luau::StringSingleton>(Literal) ? "string literal" : "boolean literal";
    if (Luau::get<Luau::UnknownType>(Value)) return "unknown";
    if (Luau::get<Luau::NeverType>(Value)) return "never";
    return "incompatible type";
}

std::string SyntaxMessage(std::string_view Message) {
    // Parser messages can contain user text. Preserve the expected grammar
    // element and never echo the token the user supplied.
    for (const auto* Prefix : {"Expected identifier", "Expected expression", "Expected type",
            "Expected statement", "Incomplete statement", "Malformed string", "Malformed number"}) {
        if (Message.compare(0, std::strlen(Prefix), Prefix) == 0) return std::string(Prefix) + ".";
    }
    for (const auto* Token : {"end", "then", "do", "until", ")", "]", "}", "(", "[", "=", ">"}) {
        const std::string Expected = std::string("Expected '") + Token + "'";
        if (Message.compare(0, Expected.size(), Expected) == 0) return Expected + ".";
    }
    return "Invalid Luau syntax.";
}

std::string TypeMessage(const Luau::TypeError& Issue) {
    if (const auto* Mismatch = Luau::get<Luau::TypeMismatch>(Issue)) {
        const std::string_view Expected = TypeLabel(Mismatch->wantedType);
        const std::string_view Actual = TypeLabel(Mismatch->givenType);
        if (Expected == Actual) return "The value does not satisfy the expected " + std::string(Expected) + ".";
        return "Expected " + std::string(Expected) + ", got " + std::string(Actual) + ".";
    }
    if (const auto* Symbol = Luau::get<Luau::UnknownSymbol>(Issue))
        return Symbol->context == Luau::UnknownSymbol::Type ? "Unknown type name." : "Unknown variable.";
    if (Luau::get<Luau::UnknownProperty>(Issue) || Luau::get<Luau::UnknownPropButFoundLikeProp>(Issue))
        return "The value's type does not define this property.";
    if (const auto* Access = Luau::get<Luau::PropertyAccessViolation>(Issue))
        return Access->context == Luau::PropertyAccessViolation::CannotWrite ? "This property is read-only." : "This property is write-only.";
    if (const auto* Call = Luau::get<Luau::CannotCallNonFunction>(Issue))
        return std::string("Cannot call a value of type ") + TypeLabel(Call->ty) + ".";
    if (Luau::get<Luau::CountMismatch>(Issue))
        return "The number of arguments or results differs from the function signature.";
    if (Luau::get<Luau::MissingProperties>(Issue)) return "The table has a different set of properties than its expected type.";
    if (Luau::get<Luau::UnknownRequire>(Issue)) return "The checker could not resolve this module.";
    return "Incompatible types. Luau diagnostic " + std::to_string(Issue.code()) + ".";
}

bool InstanceGlobal(Luau::AstExpr* Expression) {
    auto* Global = Expression->as<Luau::AstExprGlobal>();
    return Global && !std::strcmp(Global->name.value,"Instance");
}
bool InstanceWrite(Luau::AstExpr* Expression) {
    if (InstanceGlobal(Expression)) return true;
    if (auto* Field = Expression->as<Luau::AstExprIndexName>()) {
        auto* Global = Field->expr->as<Luau::AstExprGlobal>();
        return InstanceGlobal(Field->expr) || (Global && !std::strcmp(Global->name.value,"_G") && !std::strcmp(Field->index.value,"Instance"));
    }
    if (auto* Field = Expression->as<Luau::AstExprIndexExpr>()) {
        if (InstanceGlobal(Field->expr)) return true;
        auto* Global = Field->expr->as<Luau::AstExprGlobal>();
        auto* Name = Field->index->as<Luau::AstExprConstantString>();
        return Global && !std::strcmp(Global->name.value,"_G") && Name && std::string_view(Name->value.data,Name->value.size)=="Instance";
    }
    return false;
}
struct InstanceWrites : Luau::AstVisitor {
    bool Rebound = false;
    bool visit(Luau::AstExprGlobal* Node) override {
        // Environment aliases can replace builtins indirectly. This optional
        // literal check makes no claims once a source accesses that escape hatch.
        Rebound |= !std::strcmp(Node->name.value,"getfenv") || !std::strcmp(Node->name.value,"setfenv") || !std::strcmp(Node->name.value,"_G");
        return true;
    }
    bool visit(Luau::AstStatAssign* Node) override { for (auto* Variable:Node->vars) Rebound |= InstanceWrite(Variable); return true; }
    bool visit(Luau::AstStatFunction* Node) override { Rebound |= InstanceWrite(Node->name); return true; }
    bool visit(Luau::AstStatCompoundAssign* Node) override { Rebound |= InstanceWrite(Node->var); return true; }
};
struct Initializers : Luau::AstVisitor {
    Result& Output;
    const Lui::Project::Snapshot& Sources;
    const std::string& Id;
    Initializers(Result& Output,const Lui::Project::Snapshot& Sources,const std::string& Id):Output(Output),Sources(Sources),Id(Id) {}
    bool visit(Luau::AstExprCall* Call) override {
        if (Output.Truncated) return false;
        auto* Method=Call->func->as<Luau::AstExprIndexName>();
        if (!Method || Call->self || Call->args.size!=2 || !InstanceGlobal(Method->expr) || std::strcmp(Method->index.value,"new")) return true;
        auto* Class=Call->args.data[0]->as<Luau::AstExprConstantString>();
        auto* Properties=Call->args.data[1]->as<Luau::AstExprTable>();
        if (!Class || !Properties) return true;
        const std::string Name(Class->value.data,Class->value.size);
        const auto* Definition=LuiSchema::FindClass(Name);
        if (!Definition || !Definition->Creatable) return true;
        for (const auto& Item:Properties->items) {
            auto* Key=Item.key ? Item.key->as<Luau::AstExprConstantString>() : nullptr;
            if (!Key) continue; // Dynamic keys/tables and value types retain their runtime checks.
            const auto* Property=LuiSchema::FindProperty(Name,std::string(Key->value.data,Key->value.size));
            if (!Property) Add(Output,Sources,Id,"type","UnknownInitializerProperty","[LUI:TypeCheck] Unknown initializer property",Key->location);
            else if (Property->ReadOnly) Add(Output,Sources,Id,"type","ReadOnlyInitializerProperty","[LUI:TypeCheck] Readonly initializer property",Key->location);
            if (Output.Truncated) break;
        }
        return true;
    }
};
struct Resolver : Luau::FileResolver {
    Resolver(const Lui::Project::Snapshot& Sources, Result& Output, bool PreflightOnly = false)
        : Sources(Sources), Output(Output), PreflightOnly(PreflightOnly) {}
    const Lui::Project::Snapshot& Sources;
    Result& Output;
    const bool PreflightOnly;
    std::map<std::string,SourceImports> Imports;
    const char* ReportImport(const std::string& Name, const Luau::AstExprConstantString* Literal) {
        std::string Error;
        const auto* Source = Sources.Resolve(Name, std::string_view(Literal->value.data, Literal->value.size), Error);
        if (Source) return Source->Id.c_str();
        const auto* Code = ProjectCode(Error);
        Add(Output, Sources, Name, "import", Code, std::string("[LUI:Project] ") + Code, Literal->location);
        return nullptr;
    }
    std::optional<Luau::SourceCode> readSource(const Luau::ModuleName& Name) override {
        const auto* Source = Sources.GetSource(Name); if (!Source) return std::nullopt;
        if (!Imports.count(Name)) {
            Luau::Allocator Allocator; Luau::AstNameTable Names(Allocator);
            const auto Parsed = Luau::Parser::parse(Source->Bytes.data(),Source->Bytes.size(),Names,Allocator);
            SourceImports Info;
            if (PreflightOnly) {
                for (const auto& Error : Parsed.errors) {
                    Add(Output, Sources, Name, "syntax", "SyntaxError", SyntaxMessage(Error.getMessage()), Error.getLocation());
                }
            }
            if (Luau::parseMode(Parsed.hotcomments) == Luau::Mode::NoCheck) {
                for (const auto& Comment : Parsed.hotcomments) {
                    if (Luau::parseMode({Comment}) != Luau::Mode::NoCheck) continue;
                    Info.NoCheck = Comment.location;
                    break;
                }
                if (!Info.NoCheck) Info.NoCheck = Luau::Location{};
            }
            if (Parsed.root) {
                Info.Rebound = Lui::Project::RequireRebound(Parsed.root);
                Sites Visitor; Parsed.root->visit(&Visitor); Info.TypeFunction=Visitor.TypeFunction;
                if (!Info.Rebound) {
                    for (const auto* Literal : Visitor.Imports) {
                        Info.Sites.insert(Key(Literal->location.begin));
                        if (PreflightOnly && Parsed.errors.empty()) ReportImport(Name, Literal);
                    }
                }
                if (Parsed.errors.empty()) {
                    InstanceWrites Writes; Parsed.root->visit(&Writes);
                    if (!Writes.Rebound) { Initializers Constructors(Output,Sources,Name); Parsed.root->visit(&Constructors); }
                }
            }
            Imports.emplace(Name,std::move(Info));
        }
        return Luau::SourceCode{Source->Bytes, Name == Sources.GetEntry() ? Luau::SourceCode::Script : Luau::SourceCode::Module};
    }
    std::optional<Luau::ModuleInfo> resolveModule(const Luau::ModuleInfo* Context, Luau::AstExpr* Expression,
        const Luau::TypeCheckLimits&) override {
        auto* Literal = Expression->as<Luau::AstExprConstantString>();
        if (!Context || !Literal || !Imports.count(Context->name) ||
            !Imports.at(Context->name).Sites.count(Key(Literal->location.begin))) return std::nullopt;
        if (const char* Id = ReportImport(Context->name, Literal)) return Luau::ModuleInfo{Id};
        return std::nullopt;
    }
};
struct RequireMagic : Luau::MagicFunction {
    explicit RequireMagic(Resolver& Files) : Files(Files) {}
    Resolver& Files;
    Luau::MagicRequire Builtin;
    std::optional<Luau::WithPredicate<Luau::TypePackId>> handleOldSolver(Luau::TypeChecker&,
        const std::shared_ptr<Luau::Scope>&, const Luau::AstExprCall&, Luau::WithPredicate<Luau::TypePackId>) override { return std::nullopt; }
    bool infer(const Luau::MagicFunctionCallContext& Context) override {
        const auto* Literal = Lui::Project::GetLiteralImport(Context.callSite.get());
        const auto& Name = Context.constraint->moduleName ? *Context.constraint->moduleName : Context.solver->module->name;
        if (!Literal || !Files.Imports.count(Name) || Files.Imports.at(Name).Rebound) return false;
        return Builtin.infer(Context);
    }
};
struct DeadlineGuard {
    std::mutex Mutex; std::condition_variable Wake; bool Stopped=false;
    std::shared_ptr<Luau::FrontendCancellationToken> Token=std::make_shared<Luau::FrontendCancellationToken>();
    std::thread Worker;
    explicit DeadlineGuard(std::chrono::steady_clock::time_point End) {
        Token->cancelled.store(false);
        Worker=std::thread([this,End] {
            std::unique_lock<std::mutex> Lock(Mutex);
            if (!Wake.wait_until(Lock,End,[this] { return Stopped; })) Token->cancel();
        });
    }
    ~DeadlineGuard() { { std::lock_guard<std::mutex> Lock(Mutex); Stopped=true; } Wake.notify_all(); Worker.join(); }
};
bool ContainsNil(Luau::TypeId Value, Luau::TypeId Nil, std::set<Luau::TypeId>& Seen) {
    Value=Luau::follow(Value); if (Value==Nil) return true;
    if (!Seen.insert(Value).second || Seen.size()>256) return false;
    if (const auto* Union=Luau::get<Luau::UnionType>(Value))
        for (auto Option:Union->options) if (ContainsNil(Option,Nil,Seen)) return true;
    return false;
}
}
std::shared_ptr<const Result> Check(const Lui::Project::Snapshot& Sources, const std::string& Definitions,
    const Options& Settings, std::string& Error) {
    Error.clear();
    auto Fail=[&Error](const char* Code)->std::shared_ptr<const Result> { Error=std::string("[LUI:TypeCheck] ")+Code; return {}; };
    try {
        if (!Settings.DevelopmentDiagnostics || Json::parse(Sources.GetDescriptor()).at("Manifest").at("Diagnostics").at("Mode") != "Development")
            return Fail("PolicyNotSupported");
        if (Definitions.empty() || Definitions.size()>8*1024*1024 || !Lui::Project::Internal::Utf8(Definitions) ||
            !Sources.GetSource(Sources.GetEntry()) || !std::isfinite(Settings.ModuleSeconds) || Settings.ModuleSeconds<=0 || Settings.ModuleSeconds>10) return Fail("InvalidInput");
        const auto Deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        auto Canceled=[&] { return std::chrono::steady_clock::now()>Deadline || (Settings.Canceled && Settings.Canceled()); };
        if (Canceled()) return Fail("Canceled");
        const auto EffectiveDefinitions=Lui::Project::MergeDefinitions(Sources.GetDeclarations(),Definitions);
        auto Output=std::make_shared<Result>(); Output->SourceDigest=Sources.GetDigest(); Output->DefinitionsDigest=Lui::Project::Hash(EffectiveDefinitions);
        Output->Digest=Lui::Project::Hash(Json{{"SourceDigest",Output->SourceDigest},{"DefinitionsDigest",Output->DefinitionsDigest},
            {"Profile","ProjectTypesV1"},{"InitializerValidation",1},{"ConstructorSchema",Lui::Project::Hash(LuiSchema::GetJson())},
            {"LuauRevision",Json::parse(Sources.GetDescriptor()).at("LuauRevision")}}.dump());
        // Refuse known cycles before asking the analyzer to infer cyclic exports.
        std::string Validation; Lui::Project::Options Bounds; Bounds.Canceled=Canceled;
        Lui::Project::SourceIssue ImportIssue;
        if (!Lui::Project::ValidateImports(Sources, Bounds, Validation, &ImportIssue) &&
            ProjectCode(Validation) == std::string("Cycle")) {
            std::string Message = "Circular require";
            const char* Separator = ": ";
            for (const auto& Source : ImportIssue.Cycle) {
                Message += Separator + Source;
                Separator = " -> ";
            }
            Add(*Output, Sources, ImportIssue.Source, "import", "Cycle", std::move(Message), ImportIssue.Location);
            Resolver Preflight(Sources, *Output, true);
            for (const auto& Pair : Sources.GetSources()) {
                if (Canceled()) return Fail("Canceled");
                Preflight.readSource(Pair.first);
            }
            return Output;
        }
        if (Canceled()) return Fail("Canceled");
        Resolver Files(Sources,*Output);
        // User type-function bodies would execute during analysis. This initial
        // profile rejects them before the frontend is allowed to evaluate any.
        bool Unsupported = false;
        for (const auto& Pair : Sources.GetSources()) {
            if (Canceled()) return Fail("Canceled");
            Files.readSource(Pair.first);
            const auto& Info = Files.Imports.at(Pair.first);
            if (Info.TypeFunction) {
                Unsupported = true;
                Add(*Output, Sources, Pair.first, "type", "UnsupportedTypeFunction",
                    "Project type checking does not support user-defined type functions.", *Info.TypeFunction);
            }
            if (Info.NoCheck) {
                Unsupported = true;
                Add(*Output, Sources, Pair.first, "type", "UnsupportedNoCheck",
                    "Project type checking does not support --!nocheck in declared sources.", *Info.NoCheck);
            }
        }
        if (Unsupported) return Output;
        {
            Luau::Allocator Allocator; Luau::AstNameTable Names(Allocator); Luau::ParseOptions Parse;
            Parse.allowDeclarationSyntax=true;
            const auto Parsed=Luau::Parser::parse(EffectiveDefinitions.data(),EffectiveDefinitions.size(),Names,Allocator,Parse);
            if (Parsed.root) {
                Sites Visitor;
                Parsed.root->visit(&Visitor);
                if (Visitor.TypeFunction) {
                    Add(*Output, Sources, "", "project", "UnsupportedDefinitionTypeFunction",
                        "Project type checking does not support user-defined type functions in its definitions.");
                    return Output;
                }
            }
        }
        Luau::NullConfigResolver Config; Config.defaultConfig.mode=Luau::Mode::Strict;
        Luau::Frontend Frontend(Luau::SolverMode::New,&Files,&Config);
        Luau::unfreeze(Frontend.globals.globalTypes); Luau::registerBuiltinGlobals(Frontend,Frontend.globals);
        const auto Loaded=Frontend.loadDefinitionFile(Frontend.globals,Frontend.globals.globalScope,EffectiveDefinitions,"LUI",false);
        if (!Loaded.success) return Fail("DefinitionsInvalid");
        auto Binding=Frontend.globals.globalScope->linearSearchForBinding("require");
        if (!Binding) return Fail("DefinitionsInvalid");
        Luau::attachMagicFunction(Binding->typeId,std::make_shared<RequireMagic>(Files));
        Luau::freeze(Frontend.globals.globalTypes);
        DeadlineGuard Guard(Deadline);
        Luau::FrontendOptions Limits; Limits.moduleTimeLimitSec=Settings.ModuleSeconds; Limits.cancellationToken=Guard.Token;
        // Check every declared file, including modules not reachable from entry.
        for (const auto& Pair:Sources.GetSources()) {
            if (Canceled()) return Fail("Canceled");
            const auto Checked=Frontend.check(Pair.first,Limits);
            if (Guard.Token->requested()) return Fail("LimitExceeded");
            if (!Checked.timeoutHits.empty()) {
                for (const auto& Source : Checked.timeoutHits) {
                    Add(*Output, Sources, Source, "type", "ModuleTimeLimit",
                        "Type checking this module exceeded its time limit.");
                }
                return Output;
            }
        }
        for (const auto& Pair:Sources.GetSources()) {
            auto Module=Frontend.moduleResolver.getModule(Pair.first);
            if (!Module) return Fail("AnalysisFailed");
            for (const auto& Issue : Module->errors) {
                const auto* Syntax = Luau::get<Luau::SyntaxError>(Issue);
                Add(*Output, Sources, Pair.first, Syntax ? "syntax" : "type", Syntax ? "SyntaxError" : "TypeError",
                    Syntax ? SyntaxMessage(Syntax->message) : TypeMessage(Issue), Issue.location);
            }
            if (Pair.first!=Sources.GetEntry() && Module->errors.empty() && Module->returnType) {
                const auto Pack=Luau::flatten(Module->returnType);
                std::set<Luau::TypeId> Seen;
                if ((!Pack.second && Pack.first.size()!=1) || (Pack.first.size()==1 && ContainsNil(Pack.first[0],Frontend.builtinTypes->nilType,Seen)))
                    Add(*Output,Sources,Pair.first,"module","InvalidResult","[LUI:Modules] InvalidResult");
            }
        }
        std::sort(Output->Diagnostics.begin(),Output->Diagnostics.end(),[](const Diagnostic& A,const Diagnostic& B) {
            return std::tie(A.Source,A.Start.Line,A.Start.Column,A.Kind,A.Message)<std::tie(B.Source,B.Start.Line,B.Start.Column,B.Kind,B.Message);
        });
        Output->Diagnostics.erase(std::unique(Output->Diagnostics.begin(),Output->Diagnostics.end(),[](const Diagnostic& A,const Diagnostic& B) {
            return A.Source==B.Source && A.Kind==B.Kind && A.Start.Line==B.Start.Line && A.Start.Column==B.Start.Column && A.Message==B.Message;
        }),Output->Diagnostics.end());
        if (Canceled()) return Fail("Canceled");
        return Output;
    } catch (const Lui::Project::Internal::Failure& Reason) {
        return Fail(std::string(Reason.what())=="LimitExceeded" ? "LimitExceeded" : "DefinitionsInvalid");
    } catch (const std::bad_alloc&) { return Fail("LimitExceeded"); }
    catch (...) { return Fail("AnalysisFailed"); }
}
std::string Serialize(const Lui::Project::Snapshot& Sources,const Result& Value,uint64_t Generation) {
    if (Generation>9007199254740991ULL) throw std::runtime_error("[LUI:TypeCheck] InvalidInput");
    Json Output{{"version",2},{"generation",Generation},{"profile","ProjectTypesV1"},{"digest",Value.Digest},
        {"sourceDigest",Value.SourceDigest},{"definitionsDigest",Value.DefinitionsDigest},{"entry",Sources.GetEntry()},
        {"diagnosticsMode","Development"},{"redacted",false},{"truncated",Value.Truncated},{"sources",Json::array()},{"diagnostics",Json::array()}};
    for (const auto& Pair:Sources.GetSources()) {
        const auto& Source=Pair.second;
        Output["sources"].push_back({{"id",Source.Id},{"path",Source.StagedPath},{"hash",Source.Hash},{"bytes",Source.Bytes.size()},
            {"lines",1+std::count(Source.Bytes.begin(),Source.Bytes.end(),'\n')}});
    }
    for (const auto& Issue:Value.Diagnostics) {
        Json Item{{"source",Issue.Source.empty()?Json(nullptr):Json(Issue.Source)},{"kind",Issue.Kind},{"code",Issue.Code},{"message",Issue.Message}};
        Item["range"]=Issue.Source.empty()?Json(nullptr):Json{{"start",{{"line",Issue.Start.Line},{"column",Issue.Start.Column}}},
            {"end",{{"line",Issue.End.Line},{"column",Issue.End.Column}}}};
        Output["diagnostics"].push_back(std::move(Item));
    }
    auto Text=Output.dump(); if (Text.size()>MaxOutput) throw std::runtime_error("[LUI:TypeCheck] LimitExceeded"); return Text;
}
}
