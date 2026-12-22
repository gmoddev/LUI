#include "Backend.h"
#include "DesktopInventory.h"
#include "LuiProject.h"
#include "Files.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <stdexcept>
#include <cstdlib>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#include "../../runtime/diagnostics/NativeHost.h"

static void LUI_CALL NativeLog(void* Context, const char* Level, const char* Message) {
    if (std::strcmp(Level, "Error") == 0) static_cast<Lui::Diagnostics::NativeHost*>(Context)->Report(Message);
    else std::fprintf(stdout, "[LUI:%s] %s\n", Level, Message);
}

int main(int Count,char** Arguments) {
    // This dedicated host may lose its collector. Keep writes bounded and avoid
    // blocking the scheduler or terminating the app on a closed diagnostic pipe.
    std::signal(SIGPIPE, SIG_IGN);
    const int ErrorFlags = fcntl(STDERR_FILENO, F_GETFL);
    if (ErrorFlags >= 0) fcntl(STDERR_FILENO, F_SETFL, ErrorFlags | O_NONBLOCK);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    const char* Phase="Arguments";
    Lui::Diagnostics::NativeHost Diagnostics;
    LuiProject* Project=nullptr;
    struct ProjectGuard {LuiProject*& Project; ~ProjectGuard(){if(Project) Lui_ProjectRelease(Project);}} Guard{Project};
    try {
        if(Count!=3 && Count!=4 && Count!=7 && Count!=8) throw std::runtime_error("arguments");
        const std::string Mode=Arguments[1]; const auto Path=std::filesystem::absolute(std::filesystem::u8path(Arguments[2]));
        const bool Compiled=Mode=="--package";
        if(Mode!="--project" && Mode!="--script" && !Compiled) throw std::runtime_error("arguments");
        if(Compiled && ((Count!=7 && Count!=8) || std::string(Arguments[3])!="--signature" || std::string(Arguments[5])!="--publisher-key")) throw std::runtime_error("arguments");
        if(!Compiled && Count>=7) throw std::runtime_error("arguments");
        const bool NativeAllowed=(Count==4 && std::string(Arguments[3])=="--allow-native") || (Count==8 && std::string(Arguments[7])=="--allow-native");
        if(Count==8 && !NativeAllowed) throw std::runtime_error("arguments");
        if(Count==4 && !NativeAllowed) throw std::runtime_error("arguments");
        nlohmann::json Manifest; uint32_t PolicyMode=LUI_DIAGNOSTICS_DEVELOPMENT;
        if(Mode=="--project" || Compiled) {
            Phase="Preparation";
            const auto Utf8=Path.u8string(); LuiProjectOptionsV1 Options{}; Options.StructSize=sizeof(Options); Options.AbiVersion=1;
            char Error[256]{}, Site[768]{};
            const auto Signature=Compiled?std::filesystem::absolute(std::filesystem::u8path(Arguments[4])).u8string():std::string();
            const auto Publisher=Compiled?std::filesystem::absolute(std::filesystem::u8path(Arguments[6])).u8string():std::string();
            const bool Prepared=Compiled?Lui_ApplicationPrepareV1(Utf8.c_str(),Signature.c_str(),Publisher.c_str(),&Project,Error,sizeof(Error)):
                Lui_ProjectPrepareDiagnosticV1(&Options,Utf8.data(),Utf8.size(),&Project,Error,sizeof(Error),Site,sizeof(Site));
            if(!Prepared) {
                Diagnostics.Report(Error, Site); throw std::runtime_error("preparation");
            }
            LuiProjectSummaryV1 Summary{}; Summary.StructSize=sizeof(Summary); Summary.AbiVersion=1;
            Phase="Summary";
            if(!Lui_ProjectGetSummary(Project,&Summary) || Summary.DescriptorBytes>2*1024*1024) throw std::runtime_error("summary");
            Manifest=nlohmann::json::parse(Summary.Descriptor,Summary.Descriptor+Summary.DescriptorBytes).at("Manifest");
            if(Manifest.at("Diagnostics").at("Mode")=="Restricted") PolicyMode=LUI_DIAGNOSTICS_RESTRICTED;
        }
        Phase="Display";
        if(!Lui::Gtk::Backend::Initialize()) {Diagnostics.Report("[LUI:Diagnostics] StartupFailed"); std::fputs("[LUI:GTK] DisplayUnavailable\n",stderr); return 1;}
        Phase="Runtime";
        std::unique_ptr<Lui::Desktop::DesktopWindows> DesktopWindows;
        Lui::Gtk::Backend Host(PolicyMode); auto* Runtime=Host.GetRuntime();
        Lui_SetLogCallback(Runtime, &Diagnostics, NativeLog);
        if(Project) {
            Phase="Capabilities";
            const std::map<std::string,uint64_t> Known{{"NativeExtensions",1},{"HostServices",2},{"Clipboard",4},{"Dialogs",8},{"network.client",16},{"network.server",32},{"network.raw",64},{"Storage",128},{"Notifications",256},{"Tray",512}};
            uint64_t Requested=0; for(const auto& Name:Manifest.at("Capabilities")) Requested|=Known.at(Name.get<std::string>());
            if((Requested&1) && !NativeAllowed) {Diagnostics.Report("[LUI:Project] CapabilityDenied"); throw std::runtime_error("native trust");}
            LuiCapabilityDeclarationV1 Caps{sizeof(Caps),1,Requested}; if(!Lui_DeclareCapabilities(Runtime,&Caps)) throw std::runtime_error("grants");
            if ((Requested & LUI_CAPABILITY_HOST_SERVICES) && Manifest.contains("ExtensionDeclarations")) {
                bool WindowIcons = false, WindowLayout = false;
                // Optional desktop services have neutral values when the
                // compositor doesn't provide the corresponding integration.
                const auto EmptyText = +[](void*, const LuiValueV1*, uint32_t, LuiValueV1* Out) -> int {
                    *Out = {sizeof(LuiValueV1), LUI_VALUE_STRING, 0, "", 0, 0, 0};
                    return 1;
                };
                const auto UnsupportedAction = +[](void*, const LuiValueV1*, uint32_t, LuiValueV1* Out) -> int {
                    *Out = {sizeof(LuiValueV1), LUI_VALUE_NUMBER, 0, nullptr, 0, 0, 0};
                    return 1;
                };
                const auto MissingValue = +[](void*, const LuiValueV1*, uint32_t, LuiValueV1* Out) -> int {
                    *Out = {sizeof(LuiValueV1), LUI_VALUE_NUMBER, -1, nullptr, 0, 0, 0};
                    return 1;
                };
                for (const auto& Declared : Manifest.at("ExtensionDeclarations")) {
                    if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopWindowMetrics.json") {
                        Host.StartWindowMetrics();
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopWindows.json") {
                        DesktopWindows = Lui::Gtk::GetDesktopInventory(Runtime, NativeAllowed);
                        if (!DesktopWindows->Register()) throw std::runtime_error("desktop inventory registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopWindowIcons.json") {
                        WindowIcons = true;
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopWindowLayout.json") {
                        WindowLayout = true;
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopIcons.json") {
                        WindowIcons = true;
                        if (!Lui_RegisterHostMethod(Runtime, "DesktopApplicationIcons", "Read",
                            "(Self: DesktopApplicationIcons, Key: string, Pixels: number) -> string", EmptyText, nullptr))
                            throw std::runtime_error("application icons registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopApplications.json") {
                        const char* Service = "DesktopApplications";
                        if (!Lui_RegisterHostMethod(Runtime, Service, "Pinned", "(Self: DesktopApplications) -> string", EmptyText, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Search", "(Self: DesktopApplications, Query: string) -> string", EmptyText, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Retain", "(Self: DesktopApplications, Key: string) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Refresh", "(Self: DesktopApplications) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Status", "(Self: DesktopApplications) -> number", MissingValue, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, Service, "IconsChanged", "Signal"))
                            throw std::runtime_error("desktop applications registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopDrag.json") {
                        const char* Service = "DesktopDrag";
                        if (!Lui_RegisterHostMethod(Runtime, Service, "Watch", "(Self: DesktopDrag, Owner: string, Enabled: boolean) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Region", "(Self: DesktopDrag, Owner: string, X: number, Y: number, Width: number, Height: number, Caption: string) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, Service, "Motion", "Signal<number, number, number, number>")
                            || !Lui_RegisterHostSignal(Runtime, Service, "Application", "Signal<number, string>"))
                            throw std::runtime_error("DesktopDrag registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopDestinations.json") {
                        const char* Service = "DesktopDestinations";
                        if (!Lui_RegisterHostMethod(Runtime, Service, "Available", "(Self: DesktopDestinations, Key: string, Kind: string) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Location", "(Self: DesktopDestinations, Key: string) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Read", "(Self: DesktopDestinations, Key: string, Kind: string) -> string", EmptyText, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Name", "(Self: DesktopDestinations, Token: string) -> string", EmptyText, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Open", "(Self: DesktopDestinations, Token: string, Reveal: boolean) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Clear", "(Self: DesktopDestinations) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, Service, "Changed", "Signal"))
                            throw std::runtime_error("DesktopDestinations registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopEdge.json") {
                        const char* Service = "DesktopEdge";
                        if (!Lui_RegisterHostMethod(Runtime, Service, "Configure", "(Self: DesktopEdge, Owner: string, Pixels: number, Exposed: boolean) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Pointer", "(Self: DesktopEdge, Owner: string) -> number", MissingValue, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, Service, "Changed", "Signal<number, number>"))
                            throw std::runtime_error("DesktopEdge registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopShell.json") {
                        {
                            const char* Service = "DesktopEdge";
                            if (!Lui_RegisterHostMethod(Runtime, Service, "Configure", "(Self: DesktopEdge, Owner: string, Pixels: number, Exposed: boolean) -> number", UnsupportedAction, nullptr)
                                || !Lui_RegisterHostMethod(Runtime, Service, "Pointer", "(Self: DesktopEdge, Owner: string) -> number", MissingValue, nullptr)
                                || !Lui_RegisterHostSignal(Runtime, Service, "Changed", "Signal<number, number>"))
                                throw std::runtime_error("DesktopEdge registration");
                        }
                        const char* Service = "DesktopShell";
                        if (!Lui_RegisterHostMethod(Runtime, Service, "Watch", "(Self: DesktopShell, Owner: string, Enabled: boolean) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Command", "(Self: DesktopShell, Owner: string, Command: string) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Accept", "(Self: DesktopShell, Owner: string, Mode: number) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Read", "(Self: DesktopShell, Owner: string, Field: number) -> number", MissingValue, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, Service, "Changed", "Signal<number>")
                            || !Lui_RegisterHostSignal(Runtime, Service, "Heartbeat", "Signal<number>"))
                            throw std::runtime_error("DesktopShell registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopAttention.json") {
                        const char* Service = "DesktopAttention";
                        if (!Lui_RegisterHostMethod(Runtime, Service, "Watch", "(Self: DesktopAttention, Owner: string, Enabled: boolean) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, Service, "Requested", "Signal<string>"))
                            throw std::runtime_error("DesktopAttention registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopPreviews.json") {
                        const char* Service = "DesktopPreviews";
                        if (!Lui_RegisterHostMethod(Runtime, Service, "Present", "(Self: DesktopPreviews, Owner: string, Slot: number, Id: string, X: number, Y: number, Width: number, Height: number) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Clear", "(Self: DesktopPreviews, Owner: string) -> number", UnsupportedAction, nullptr))
                            throw std::runtime_error("desktop previews registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopSystem.json") {
                        const char* Service = "DesktopSystem";
                        if (!Lui_RegisterHostMethod(Runtime, Service, "Text", "(Self: DesktopSystem, Key: string) -> string", EmptyText, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Action", "(Self: DesktopSystem, Role: string, Open: boolean) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "Modifiers", "(Self: DesktopSystem) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, Service, "WatchLauncher", "(Self: DesktopSystem, Owner: string, Enabled: boolean) -> number", UnsupportedAction, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, Service, "LauncherChanged", "Signal<number, number>")
                            || !Lui_RegisterHostSignal(Runtime, Service, "ClockChanged", "Signal")
                            || !Lui_RegisterHostSignal(Runtime, Service, "StatusChanged", "Signal")
                            || !Lui_RegisterHostSignal(Runtime, Service, "Wheel", "Signal<number, number, number, number>"))
                            throw std::runtime_error("desktop system registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopLaunchers.json") {
                        const auto Empty = +[](void*, const LuiValueV1*, uint32_t, LuiValueV1* Out) -> int {
                            *Out = {sizeof(LuiValueV1), LUI_VALUE_STRING, 0, "", 0, 0, 0};
                            return 1;
                        };
                        const auto Unavailable = +[](void*, const LuiValueV1*, uint32_t, LuiValueV1* Out) -> int {
                            *Out = {sizeof(LuiValueV1), LUI_VALUE_NUMBER, 0, nullptr, 0, 0, 0};
                            return 1;
                        };
                        if (!Lui_RegisterHostMethod(Runtime, "DesktopLaunchers", "Match", "(Self: DesktopLaunchers, Id: string) -> string", Empty, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, "DesktopLaunchers", "Name", "(Self: DesktopLaunchers, Key: string) -> string", Empty, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, "DesktopLaunchers", "Icon", "(Self: DesktopLaunchers, Key: string) -> string", Empty, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, "DesktopLaunchers", "Launch", "(Self: DesktopLaunchers, Key: string) -> number", Unavailable, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, "DesktopLaunchers", "SystemTool", "(Self: DesktopLaunchers, Role: string, Open: boolean) -> number", Unavailable, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, "DesktopLaunchers", "Changed", "Signal"))
                            throw std::runtime_error("desktop launchers registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopPreferences.json") {
                        const auto Unavailable = +[](void*, const LuiValueV1*, uint32_t, LuiValueV1* Out) -> int {
                            *Out = {sizeof(LuiValueV1), LUI_VALUE_NUMBER, -1, nullptr, 0, 0, 0};
                            return 1;
                        };
                        if (!Lui_RegisterHostMethod(Runtime, "DesktopPreferences", "Read",
                                "(Self: DesktopPreferences, Key: string) -> number", Unavailable, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, "DesktopPreferences", "Changed", "Signal"))
                            throw std::runtime_error("desktop preference registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopPanel.json") {
                        const auto Unsupported = +[](void*, const LuiValueV1*, uint32_t, LuiValueV1* Out) -> int {
                            *Out = {sizeof(LuiValueV1), LUI_VALUE_NUMBER, 0, nullptr, 0, 0, 0};
                            return 1;
                        };
                        if (!Lui_RegisterHostMethod(Runtime, "DesktopPanel", "Reserve",
                                "(Self: DesktopPanel, Name: string, Monitor: number, Edge: string, Thickness: number, AvoidAutoHide: boolean) -> number", Unsupported, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, "DesktopPanel", "Release",
                                "(Self: DesktopPanel, Name: string) -> number", Unsupported, nullptr))
                            throw std::runtime_error("desktop panel registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopSurface.json") {
                        // Keep compositor-owned windows on the ordinary-window path.
                        const auto Unsupported = +[](void*, const LuiValueV1*, uint32_t, LuiValueV1* Out) -> int {
                            *Out = {sizeof(LuiValueV1), LUI_VALUE_NUMBER, 0, nullptr, 0, 0, 0};
                            return 1;
                        };
                        if (!Lui_RegisterHostMethod(Runtime, "DesktopSurface", "Configure",
                                "(Self: DesktopSurface, Name: string, Borderless: boolean, InSwitchers: boolean, ActivateOnShow: boolean) -> number", Unsupported, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, "DesktopSurface", "WorkArea",
                                "(Self: DesktopSurface, Name: string, Monitor: number, Field: number) -> number", Unsupported, nullptr)
                            || !Lui_RegisterHostMethod(Runtime, "DesktopSurface", "Activate",
                                "(Self: DesktopSurface, Name: string) -> number", Unsupported, nullptr)
                            || !Lui_RegisterHostSignal(Runtime, "DesktopSurface", "ActivationChanged", "Signal<number>")
                            || !Lui_RegisterHostSignal(Runtime, "DesktopSurface", "WorkAreaChanged", "Signal"))
                            throw std::runtime_error("desktop surface registration");
                    } else if (std::filesystem::path(Declared.get<std::string>()).filename() == "DesktopPlacement.json") {
                        const auto Unsupported = +[](void*, const LuiValueV1*, uint32_t, LuiValueV1* Out) -> int {
                            *Out = {sizeof(LuiValueV1), LUI_VALUE_NUMBER, 0, nullptr, 0, 0, 0};
                            return 1;
                        };
                        if (!Lui_RegisterHostMethod(Runtime, "DesktopPlacement", "AlignBottom",
                            "(Self: DesktopPlacement, Name: string, Width: number, Height: number, Gap: number) -> number",
                            Unsupported, nullptr)) throw std::runtime_error("desktop placement registration");
                    }
                }
                if (WindowLayout && (!DesktopWindows || !DesktopWindows->RegisterLayout()))
                    throw std::runtime_error("desktop layout registration requires desktop inventory");
                if (WindowIcons && (!DesktopWindows || !DesktopWindows->RegisterIcons()))
                    throw std::runtime_error("desktop icon registration requires desktop inventory");
            }
            Host.StartFiles();
            if(Manifest.contains("Storage")) {
                Phase="StorageUnavailable";
                const auto* Home=std::getenv("HOME"); const auto Root=Path.parent_path().u8string();
                if(!Home || Lui_InstallProjectStorageV1(Runtime,Project,Home,Root.c_str())) {Diagnostics.Report("[LUI:Project] StorageUnavailable"); throw std::runtime_error("storage provisioning");}
            }
            if(Manifest.contains("NetworkPolicy")) {
                Phase="NetworkPolicy";
                const auto& Data=Manifest.at("NetworkPolicy");
                LuiNetworkPolicyV1 Policy{sizeof(Policy),1,(Data.at("ClientLoopbackOnly").get<bool>()?1u:0u)|(Data.at("ServerLoopbackOnly").get<bool>()?2u:0u),
                    Data.at("ClientPortMin"),Data.at("ClientPortMax"),Data.at("ServerPortMin"),Data.at("ServerPortMax")};
                if(!Lui_SetNetworkPolicy(Runtime,&Policy)) throw std::runtime_error("network policy");
            }
            Phase="Assets";
            Lui::Project::Internal::Anchor Root(Path.parent_path());
            for(const auto& Name:Manifest.at("Assets")) {
                const auto Relative=Name.get<std::string>();
                if(Compiled) {
                    uint64_t Required=0;
                    if(!Lui_ProjectCopyResourceV1(Project,Relative.c_str(),nullptr,0,&Required) || Required>16*1024*1024) throw std::runtime_error("resource");
                    std::string Bytes(Required,'\0');
                    if(!Lui_ProjectCopyResourceV1(Project,Relative.c_str(),Bytes.data(),Bytes.size(),&Required)) throw std::runtime_error("resource");
                    Host.SetAsset(Relative,std::move(Bytes));
                } else Host.SetAsset(Relative,Root.Read(Relative,16*1024*1024,{}).Bytes);
            }
            if(Requested&1) {LuiProjectNativeOptionsV1 Options{sizeof(Options),1,LUI_PROJECT_NATIVE_TRUSTED,0}; if(!Lui_LoadProjectNative(Runtime,Project,&Options)) throw std::runtime_error("native binding");}
            Phase="Execution";
            LuiProjectRunOptionsV1 Options{sizeof(Options),1,0,0,0}; if(!Lui_RunProject(Runtime,Project,&Options)) throw std::runtime_error("execution");
            Lui_ProjectRelease(Project); Project=nullptr;
        } else {
            Lui::Project::Internal::Anchor Root(Path.parent_path()); auto Source=Root.Read(Path.filename().u8string(),8*1024*1024,{}).Bytes;
            if(Source.find('\0')!=std::string::npos || !Lui_RunScript(Runtime,Source.c_str(),"Entry")) throw std::runtime_error("script");
        }
        Diagnostics.Running = true;
        while(Host.HasWindows()) {
            if (DesktopWindows) DesktopWindows->Pump();
            Host.Pump();
            g_usleep(16000);
        }
        const char* ImageDiagnostics=std::getenv("LUI_IMAGE_DIAGNOSTICS");
        const bool ReportImages=PolicyMode==LUI_DIAGNOSTICS_DEVELOPMENT && ImageDiagnostics && std::string_view(ImageDiagnostics)=="1";
        if(ReportImages) std::fprintf(stdout,"[LUI:ImageResources] BeforeStop %s\n",Host.ImageMetrics().c_str());
        Host.Stop();
        if(ReportImages) std::fprintf(stdout,"[LUI:ImageResources] AfterStop %s\n",Host.ImageMetrics().c_str());
        return 0;
    } catch(...) {if (!Diagnostics.StartupReported) Diagnostics.Report("[LUI:Diagnostics] StartupFailed"); std::fprintf(stderr,"[LUI:GTK] StartupFailed %s\n",Phase); return 1;}
}
