#include "Backend.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <thread>
#include <cstring>
using Json=nlohmann::json;
using Lui::Gtk::Backend;
namespace Lui::Gtk {
struct Qualification {
    static GtkWidget* Widget(Backend& Host,int Id) {return Host.Views.at(Id)->Native;}
    static size_t Count(Backend& Host) {return Host.Views.size();}
};
}
static void Require(bool Value,const char* Message) {if(!Value) throw std::runtime_error(Message);}
static void Settle(Backend& Host) {
    for(int Index=0;Index<20;++Index) {Host.Pump();std::this_thread::sleep_for(std::chrono::milliseconds(5));}
}
static void Run(Backend& Host,const std::string& Source) {
    Require(Lui_RunScript(Host.GetRuntime(),Source.c_str(),"GtkAppearance")==1,Lui_GetLastError(Host.GetRuntime()));Settle(Host);
}
static Json Tree(Backend& Host) {const auto* Text=Lui_GetPreviewTreeJson(Host.GetRuntime());Require(Text,"Snapshot");return Json::parse(Text);}
static int Find(Backend& Host,const char* Name) {for(const auto& Node:Tree(Host)) if(Node.at("name")==Name) return Node.at("id");throw std::runtime_error("Missing native control");}
static void Capture(GtkWidget* Window,const std::filesystem::path& Path) {
    auto* Paintable=gtk_widget_paintable_new(Window);auto* Snapshot=gtk_snapshot_new();
    const int Width=gtk_widget_get_width(Window),Height=gtk_widget_get_height(Window);Require(Width>0&&Height>0,"Unallocated native window");
    gdk_paintable_snapshot(Paintable,GDK_SNAPSHOT(Snapshot),Width,Height);
    auto* Node=gtk_snapshot_free_to_node(Snapshot);g_object_unref(Paintable);Require(Node,"Empty native snapshot");
    auto* Renderer=gtk_native_get_renderer(GTK_NATIVE(Window));Require(Renderer,"Native renderer unavailable");
    auto* Texture=gsk_renderer_render_texture(Renderer,Node,nullptr);gsk_render_node_unref(Node);Require(Texture,"Native texture unavailable");
    const bool Saved=gdk_texture_save_to_png(Texture,Path.string().c_str());g_object_unref(Texture);Require(Saved,"PNG capture failed");
}
int main(int Count,char** Arguments) {
    try {
        Require(Count==4,"Expected fixture, output directory and Legacy/Modern mode");
        Require(Backend::Initialize(),"GTK unavailable");Backend Host;
        std::ifstream Source(Arguments[1]);const std::string Script((std::istreambuf_iterator<char>(Source)),{});Require(!Script.empty(),"Empty fixture");Run(Host,Script);
        const std::filesystem::path Output=Arguments[2];std::filesystem::create_directories(Output);
        const bool Modern=std::string(Arguments[3])=="Modern";
        int WindowId=0,InputId=0;
        for(const auto& Node:Tree(Host)) {if(Node.at("className")=="Window") WindowId=Node.at("id");if(!InputId&&Node.at("className")=="TextBox")InputId=Node.at("id");}
        Require(WindowId&&InputId,"Fixture controls missing");
        auto* Window=Lui::Gtk::Qualification::Widget(Host,WindowId);auto* Input=Lui::Gtk::Qualification::Widget(Host,InputId);
        Require(GTK_IS_EDITABLE(Input),"Native editable missing");
        Capture(Window,Output/(Modern?"Initial.png":"Legacy.png"));
        size_t Controls=Lui::Gtk::Qualification::Count(Host);
        gtk_editable_set_text(GTK_EDITABLE(Input),"Native synthetic selection");gtk_widget_grab_focus(Input);Settle(Host);
        gtk_editable_select_region(GTK_EDITABLE(Input),1,4);Settle(Host);
        int InitialBegin=0,InitialEnd=0;
        Require(gtk_editable_get_selection_bounds(GTK_EDITABLE(Input),&InitialBegin,&InitialEnd)&&InitialBegin==1&&InitialEnd==4,"Native initial selection missing");
        auto* Focus=gtk_root_get_focus(GTK_ROOT(Window));
        Json Samples=Json::array();
        for(int Index=0;Index<201;++Index) {
            const auto Started=std::chrono::steady_clock::now();
            const std::string Operation="local W=app:GetService('WindowService'):GetWindows()[1];for _, V in W:GetDescendants() do if V.ClassName=='TextButton' then V.TextSize="+std::string(Index%2==0?"14":"16")+";break end end;W.Size=UDim2.fromOffset("+std::string(Index%2==0?"780":"900")+",760)";
            Require(Lui_RunScript(Host.GetRuntime(),Operation.c_str(),"GtkAppearanceMutation")==1,"Mutation failed");Host.Pump();
            if(Index) Samples.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-Started).count());
        }
        Settle(Host);
        int LegacyBegin=0,LegacyEnd=0;
        Require(gtk_editable_get_selection_bounds(GTK_EDITABLE(Input),&LegacyBegin,&LegacyEnd)&&LegacyBegin==1&&LegacyEnd==4,"Legacy mutation changed selection");
        if(Modern) {
            Run(Host,"UndoInput=Instance.new('TextBox',{Parent=app:GetService('WindowService'):GetWindows()[1],Name='UndoInput',Multiline=true,Position=UDim2.fromOffset(-1000,-1000),Size=UDim2.fromOffset(180,60)})");
            const int UndoId=Find(Host,"UndoInput");auto* UndoWidget=Lui::Gtk::Qualification::Widget(Host,UndoId);
            Require(GTK_IS_TEXT_VIEW(UndoWidget),"Native multiline editor missing");
            auto* Buffer=gtk_text_view_get_buffer(GTK_TEXT_VIEW(UndoWidget));
            gtk_text_buffer_set_enable_undo(Buffer,FALSE);gtk_text_buffer_set_text(Buffer,"seed",-1);gtk_text_buffer_set_enable_undo(Buffer,TRUE);
            GtkTextIter End;gtk_text_buffer_get_end_iter(Buffer,&End);gtk_text_buffer_begin_user_action(Buffer);gtk_text_buffer_insert(Buffer,&End,"!",1);gtk_text_buffer_end_user_action(Buffer);Settle(Host);
            Require(gtk_text_buffer_get_can_undo(Buffer),"Native undoable edit missing");
            Controls=Lui::Gtk::Qualification::Count(Host);
            for(const char* Profile:{"Native","Portable"}) for(const char* Mode:{"Light","Dark"}) {
                Run(Host,"local W=app:GetService('WindowService'):GetWindows()[1];W.AppearanceProfile='"+std::string(Profile)+"';W.ColorMode='"+Mode+"'");
                Require(Lui::Gtk::Qualification::Widget(Host,InputId)==Input&&Lui::Gtk::Qualification::Count(Host)==Controls,"Native control identity changed");
                Require(Lui::Gtk::Qualification::Widget(Host,UndoId)==UndoWidget,"Native multiline control replaced");
                Require(std::strcmp(gtk_editable_get_text(GTK_EDITABLE(Input)),"Native synthetic selection")==0,"Native text changed");
                int Begin=0,End=0;Require(gtk_editable_get_selection_bounds(GTK_EDITABLE(Input),&Begin,&End)&&Begin==1&&End==4,"Native selection changed");
                if(Focus) Require(gtk_root_get_focus(GTK_ROOT(Window))==Focus,"Native focus changed");
                if(std::string(Mode)=="Dark") for(const auto& Row:Tree(Host)) if(Row.at("name")=="NotificationsDefault") {
                    std::vector<GtkWidget*> Pending{Lui::Gtk::Qualification::Widget(Host,Row.at("id"))};
                    while(!Pending.empty()) {
                        auto* Widget=Pending.back();Pending.pop_back();
                        if(GTK_IS_LABEL(Widget)) {GdkRGBA Color;gtk_style_context_get_color(gtk_widget_get_style_context(Widget),&Color);std::cout<<"[LUI:GtkAppearance] "<<Profile<<" child foreground "<<Color.red<<","<<Color.green<<","<<Color.blue<<'\n';Require(Color.red>0.5f,"Dark native child foreground");}
                        for(auto* Child=gtk_widget_get_first_child(Widget);Child;Child=gtk_widget_get_next_sibling(Child)) Pending.push_back(Child);
                    }
                }
                Capture(Window,Output/(std::string(Profile)+Mode+".png"));
            }
            Run(Host,"LateCheck=Instance.new('CheckBox',{Parent=app:GetService('WindowService'):GetWindows()[1],Name='LateCheck',Text='Dark creation',Position=UDim2.fromOffset(-1000,-1100)})");
            auto* LateCheck=Lui::Gtk::Qualification::Widget(Host,Find(Host,"LateCheck"));
            GdkRGBA LateColor;gtk_style_context_get_color(gtk_widget_get_style_context(gtk_widget_get_last_child(LateCheck)),&LateColor);
            Require(LateColor.red>0.5f,"Dark newly created child foreground");
            Run(Host,"for _, V in app:GetService('WindowService'):GetWindows()[1]:GetDescendants() do if V.ClassName=='TextButton' then V.TextColor3=Color3.new(0.13,0.27,0.39);break end end");
            g_object_set(gtk_settings_get_default(),"gtk-theme-name","HighContrast",nullptr);Settle(Host);
            Run(Host,"assert(app:GetService('ThemeService').CurrentTheme=='HighContrast')");
            int ContrastBegin=0,ContrastEnd=0;
            Require(gtk_editable_get_selection_bounds(GTK_EDITABLE(Input),&ContrastBegin,&ContrastEnd)&&ContrastBegin==1&&ContrastEnd==4,"Contrast changed native selection");
            Capture(Window,Output/"HighContrast.png");
            Run(Host,"for _, V in app:GetService('WindowService'):GetWindows()[1]:GetDescendants() do if V.ClassName=='ScrollingFrame' then V.CanvasPosition=Vector2.new(0,420) end end");
            Capture(Window,Output/"LowerContent.png");
            auto BufferText=[&] {GtkTextIter First,Last;gtk_text_buffer_get_bounds(Buffer,&First,&Last);gchar* Text=gtk_text_buffer_get_text(Buffer,&First,&Last,TRUE);std::string Value=Text;g_free(Text);return Value;};
            Require(gtk_text_buffer_get_can_undo(Buffer),"Appearance cleared native Undo");
            gtk_text_buffer_undo(Buffer);Settle(Host);Require(BufferText()=="seed","Native Undo changed");
            gtk_text_buffer_redo(Buffer);Settle(Host);Require(BufferText()=="seed!","Native Redo changed");
        }
        Json Report={{"Scope","NativeGtkXvfbCairo"},{"Modern",Modern},{"GtkVersion",std::to_string(gtk_get_major_version())+"."+std::to_string(gtk_get_minor_version())+"."+std::to_string(gtk_get_micro_version())},
            {"Controls",Controls},{"FocusAdmitted",Focus!=nullptr},{"MultilineUndoRedo",Modern},{"LegacyMutationSamplesMs",Samples},
            {"Limitations",{"No physical display latency or human screen-reader/IME qualification.","Mutations measure owner admission, not completed native paint."}}};
        std::ofstream(Output/"Report.json")<<Report.dump(2)<<'\n';
        std::cout<<"[LUI:GtkAppearance] Native capture and identity/selection checks passed\n";return 0;
    } catch(const std::exception& Error) {std::cerr<<"[LUI:GtkAppearance] "<<Error.what()<<'\n';return 1;}
}
