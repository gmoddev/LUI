#pragma once
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>

namespace Lui::Diagnostics {
// Versioned host records carry fixed codes and optional Development source
// locations from project preparation. A host owns one emitter per process.
struct NativeHost {
    bool Running = false;
    bool StartupReported = false;
    unsigned Records = 0;
    static const char* GetCode(std::string_view Message) {
        for (const auto* Code : {"UnknownCapability", "DuplicateCapability", "NetworkClientRequired", "NetworkServerRequired",
                "NetworkRawRequired", "HostServicesRequired", "ClipboardUnavailable", "DialogsUnavailable", "ProviderUnavailable",
                "InspectorUnsupported", "CapabilityDenied", "StorageUnavailable", "InvalidManifest", "MissingFile", "CompileFailed",
                "InvalidPath", "MissingModule", "ForbiddenImport", "EntryImportDenied", "Cycle", "InvalidResult", "LoadFailed",
                "InitializationEffect", "YieldNotAllowed", "OperationFailed", "StartupFailed"}) {
            for (const auto* System : {"Project", "Modules", "Capabilities", "Preview", "Diagnostics"}) {
                const std::string Fixed = std::string("[LUI:") + System + "] " + Code;
                if (Message == Fixed || (std::strcmp(System, "Capabilities") == 0 && Message.size() >= Fixed.size() &&
                        Message.substr(Message.size() - Fixed.size()) == Fixed)) return Code;
            }
        }
        return nullptr;
    }
    // Site is the optional JSON from Lui_ProjectPrepareDiagnosticV1, never a log payload.
    void Report(std::string_view Message, const char* Site = "") {
        if (Records >= 256) return;
        ++Records;
        const char* Code = GetCode(Message);
        if (!Code) Code = Running ? "OperationFailed" : "StartupFailed";
        if (!Running && *Site)
            std::fprintf(stderr, "[LUI:Diagnostic] {\"Version\":2,\"Code\":\"%s\",\"Phase\":\"Startup\",\"Location\":%s}\n", Code, Site);
        else
            std::fprintf(stderr, "[LUI:Diagnostic] {\"Version\":1,\"Code\":\"%s\",\"Phase\":\"%s\"}\n", Code, Running ? "Runtime" : "Startup");
        std::fflush(stderr);
        if (!Running) StartupReported = true;
    }
};
}
