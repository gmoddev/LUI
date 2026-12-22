// Native project entry point. Small desktop applications can use the core
// renderer and Windows inventory without bootstrapping a managed runtime.
// Projects that require the wider managed desktop service set use Desktop.cs.
#include "Direct2D.h"
#include "LuiApplicationServices.h"
#include "LuiProject.h"
#include "../../runtime/diagnostics/NativeHost.h"
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <memory>
#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

extern "C" {
LUI_API void* LUI_CALL Lui_StartWindowsInventory(LuiRuntime*, int, void (LUI_CALL*)());
LUI_API void LUI_CALL Lui_PumpWindowsInventory(void*);
LUI_API void LUI_CALL Lui_StopWindowsInventory(void*);
LUI_API void LUI_CALL Lui_WindowsInventoryDisplaysChanged(void*);
LUI_API int LUI_CALL Lui_RegisterWindowsInventoryIcons(void*);
LUI_API int LUI_CALL Lui_RegisterWindowsInventoryLayout(void*);
}

namespace {
namespace Fs = std::filesystem;
using Json = nlohmann::json;
// This standalone executable runs one project. Inventory notifications can
// arrive off the owner thread and must only post a wake.
std::atomic<void*> WakeWindow{nullptr};
void LUI_CALL Notify() { Lui_Direct2DWake(WakeWindow.load()); }

struct ProjectHost {
    LuiProject* Project = nullptr;
    LuiRuntime* Runtime = nullptr;
    LuiDirect2D* Renderer = nullptr;
    void* Inventory = nullptr;

    ~ProjectHost() {
        WakeWindow=nullptr;
        if (Runtime) Lui_Destroy(Runtime);
        if (Inventory) Lui_StopWindowsInventory(Inventory);
        if (Renderer) Lui_ReleaseDirect2D(Renderer);
        if (Project) Lui_ProjectRelease(Project);
    }

    int Run(const Fs::path& Path, bool Trusted) {
        auto Utf8=Path.u8string();
        LuiProjectOptionsV1 Prepare{sizeof(Prepare),1};
        Lui::Diagnostics::NativeHost Diagnostics;
        char Error[256]{}, Site[768]{};
        if (!Lui_ProjectPrepareDiagnosticV1(&Prepare, Utf8.c_str(), Utf8.size(), &Project, Error, sizeof(Error), Site, sizeof(Site))) {
            Diagnostics.Report(Error, Site);
            return 3;
        }
        LuiProjectSummaryV1 Summary{sizeof(Summary),1};
        if (!Lui_ProjectGetSummary(Project,&Summary) || Summary.DescriptorBytes>2097152) return 3;
        auto Manifest=Json::parse(Summary.Descriptor,Summary.Descriptor+Summary.DescriptorBytes).at("Manifest");
        bool Restricted=Manifest.at("Diagnostics").at("Mode")=="Restricted";
        LuiDiagnosticPolicyV1 Policy{sizeof(Policy),1,Restricted?LUI_DIAGNOSTICS_RESTRICTED:LUI_DIAGNOSTICS_DEVELOPMENT,0};
        Runtime=Lui_CreateWithPolicy(&Policy);
        if (!Runtime) return 4;
        LuiDirect2DServices Services{sizeof(Services),1,this,
            [](void* Context,int,void*,LuiSurfaceEvent Event,const char*) {
                if (Event==LuiSurfaceEvent::Displays && static_cast<ProjectHost*>(Context)->Inventory)
                    Lui_WindowsInventoryDisplaysChanged(static_cast<ProjectHost*>(Context)->Inventory);
                return 1;
            },
            [](void* Context) {
                if (auto* Provider=static_cast<ProjectHost*>(Context)->Inventory) Lui_PumpWindowsInventory(Provider);
                return 1;
            },nullptr};
        Renderer=Lui_CreateDirect2D(Runtime,&Services);
        if (!Renderer) return 4;
        WakeWindow=Lui_Direct2DWakeWindow(Renderer);
        uint64_t Grants=0;
        for (auto& Item : Manifest.at("Capabilities")) {
            if (Item=="HostServices") Grants|=LUI_CAPABILITY_HOST_SERVICES;
            else if (Item=="Storage") Grants|=LUI_CAPABILITY_STORAGE;
            else return 5;
        }
        LuiCapabilityDeclarationV1 Declaration{sizeof(Declaration),1,Grants};
        if (!Lui_DeclareCapabilities(Runtime,&Declaration) || Lui_InstallWindowsDesktopV1(Runtime)!=0) return 5;
        if (Grants&LUI_CAPABILITY_STORAGE) {
            PWSTR Folder=nullptr;
            if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DEFAULT,nullptr,&Folder))) return 5;
            std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> Root(Folder,CoTaskMemFree);
            if (Lui_InstallProjectStorageV1(Runtime,Project,Fs::path(Folder).u8string().c_str(),
                Path.parent_path().u8string().c_str())!=0) return 5;
        }
        bool Windows=false, Icons=false, Layout=false;
        if (Manifest.contains("ExtensionDeclarations")) {
            for (auto& Item : Manifest.at("ExtensionDeclarations")) {
                auto Name=Fs::u8path(Item.get<std::string>()).filename();
                if (Name=="DesktopWindows.json") Windows=true;
                else if (Name=="DesktopWindowIcons.json") Icons=true;
                else if (Name=="DesktopWindowLayout.json") Layout=true;
                else return 5; // No synthetic service registrations or implicit backend fallback.
            }
        }
        if (Windows) {
            Inventory=Lui_StartWindowsInventory(Runtime,Trusted?1:0,Notify);
            if (!Inventory) return 5;
        }
        if (Icons && (!Inventory || !Lui_RegisterWindowsInventoryIcons(Inventory))) return 5;
        if (Layout && (!Inventory || !Lui_RegisterWindowsInventoryLayout(Inventory))) return 5;
        for (auto& Item : Manifest.at("Assets")) {
            auto Name=Item.get<std::string>();
            if (!Lui_RegisterAsset(Runtime,Name.c_str())) return 6;
            std::ifstream File(Path.parent_path()/Fs::u8path(Name),std::ios::binary | std::ios::ate);
            if (!File) return 6;
            auto Length=File.tellg();
            if (Length<=0 || Length>1048576) continue;
            std::vector<char> Bytes(static_cast<size_t>(Length));
            if (!File.seekg(0).read(Bytes.data(),Length) || !Lui_Direct2DCapture(Renderer,Name.c_str(),Bytes.data(),uint32_t(Bytes.size()))) return 6;
        }
        LuiProjectRunOptionsV1 Options{sizeof(Options),1};
        if (!Lui_RunProject(Runtime, Project, &Options)) {
            const char* Reason = Lui_GetLastError(Runtime);
            Diagnostics.Report(Reason ? Reason : "");
            return 7;
        }
        return Lui_Direct2DRun(Renderer) ? 0 : 8;
    }
};
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int Count=0;
    auto Args=CommandLineToArgvW(GetCommandLineW(),&Count);
    if (!Args) return 2;
    std::unique_ptr<wchar_t*,decltype(&LocalFree)> Release(Args,LocalFree);
    if (Count<3 || Count>4 || wcscmp(Args[1],L"--project") || (Count==4 && wcscmp(Args[3],L"--allow-native"))) return 2;
    if (FAILED(OleInitialize(nullptr))) return 3;
    int Status=1;
    try {
        ProjectHost Host;
        Status=Host.Run(Fs::absolute(Args[2]),Count==4);
    } catch (...) { Status=1; }
    OleUninitialize();
    if (Status) std::fprintf(stderr,"[LUI:Direct2D] Native project failed (%d)\n",Status);
    return Status;
}
