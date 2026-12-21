#include "Backend.h"
#include "LuiProject.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <chrono>
#include <thread>
using Json=nlohmann::json;
static void Check(bool Value,const char* Code) {if(!Value) throw std::runtime_error(Code);}
static GtkWidget* Find(GtkWidget* Root,GType Type) {
    if(G_TYPE_CHECK_INSTANCE_TYPE(Root,Type)) return Root;
    for(auto* Child=gtk_widget_get_first_child(Root);Child;Child=gtk_widget_get_next_sibling(Child))
        if(auto* Found=Find(Child,Type)) return Found;
    return nullptr;
}
int main(int Count,char** Arguments) {
    try {
        Check(Count==5,"Package Signature Publisher Report");
        LuiProject* Project=nullptr;char Error[256]{};
        Check(Lui_ApplicationPrepareV1(Arguments[1],Arguments[2],Arguments[3],&Project,Error,sizeof(Error)),Error);
        Check(Lui::Gtk::Backend::Initialize(),"DisplayUnavailable");
        Lui::Gtk::Backend Host(LUI_DIAGNOSTICS_RESTRICTED);auto* Runtime=Host.GetRuntime();
        LuiProjectSummaryV1 Summary{sizeof(Summary),1};Check(Lui_ProjectGetSummary(Project,&Summary),"Summary");
        const auto Descriptor=Json::parse(Summary.Descriptor);
        for(const auto& Asset:Descriptor.at("Manifest").at("Assets")) {
            auto Name=Asset.get<std::string>();uint64_t Size=0;
            Check(Lui_ProjectCopyResourceV1(Project,Name.c_str(),nullptr,0,&Size),"AssetSize");
            std::string Bytes(Size,'\0');Check(Lui_ProjectCopyResourceV1(Project,Name.c_str(),Bytes.data(),Bytes.size(),&Size),"AssetCopy");
            Host.SetAsset(Name,std::move(Bytes));
        }
        LuiProjectRunOptionsV1 Run{sizeof(Run),1};Check(Lui_RunProject(Runtime,Project,&Run),Lui_GetLastError(Runtime));Lui_ProjectRelease(Project);
        GtkWidget* Window=nullptr;GtkWidget* Button=nullptr;GtkWidget* Picture=nullptr;
        for(int Attempt=0;Attempt<150;++Attempt) {
            Host.Pump();auto* Windows=gtk_window_get_toplevels();
            if(g_list_model_get_n_items(Windows)>0) {
                auto* Item=G_OBJECT(g_list_model_get_item(Windows,0));Window=GTK_WIDGET(Item);
                Button=Find(Window,GTK_TYPE_BUTTON);Picture=Find(Window,GTK_TYPE_PICTURE);g_object_unref(Item);
            }
            if(Window && Button && Picture && gtk_picture_get_paintable(GTK_PICTURE(Picture))) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        Check(Window && GTK_IS_WINDOW(Window) && Button && Picture,"NativeWidgets");
        Check(gtk_picture_get_paintable(GTK_PICTURE(Picture)),"DecodedResource");
        g_signal_emit_by_name(Button,"clicked");Host.Pump();
        Check(std::string(gtk_button_get_label(GTK_BUTTON(Button)))=="Activated","NativeButtonAction");
        gtk_window_close(GTK_WINDOW(Window));Host.Pump();Check(!Host.HasWindows(),"WindowRetirement");Host.Stop();
        Json Report{{"Passed",true},{"NativeWindow",true},{"NativeButton",true},{"Activated",true},{"ImageLoaded",true},
            {"Scope","GTK widgets and resource on isolated Xvfb display; no physical display/AT/driver qualification"}};
        std::ofstream File(Arguments[4]);File<<Report.dump(2);std::cout<<Report.dump()<<std::endl;return 0;
    } catch(const std::exception& Error) {std::cerr<<"[LUI:GtkPackage] "<<Error.what()<<std::endl;return 1;}
}
