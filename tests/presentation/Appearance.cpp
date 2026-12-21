#include "LuiRuntime.h"
#include "../../runtime/internal/State.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <map>
#include <string>
using Json=nlohmann::json;
namespace {
struct Recording {int Created=0,Destroyed=0,Styles=0;std::map<int,Json> Projection;};
int Create(void* Context,int,const char*) {++static_cast<Recording*>(Context)->Created;return 1;}
int Property(void* Context,int Id,const char* Name,const char* Value) {
    auto& Record=*static_cast<Recording*>(Context);
    if(std::string(Name)=="__Style") {++Record.Styles;Record.Projection[Id]=Json::parse(Value);}return 1;
}
int Parent(void*,int,int) {return 1;}
int Arrange(void*,int,double,double,double,double,int) {return 1;}
int Destroy(void* Context,int) {++static_cast<Recording*>(Context)->Destroyed;return 1;}
int Present(void*,int,int,double,double,double,double,int,int) {return 1;}
void Require(bool Value,const char* Message) {if(!Value) throw std::runtime_error(Message);}
void Run(LuiRuntime* Runtime,const char* Source) {Require(Lui_RunScript(Runtime,Source,"AppearanceConformance")==1,Lui_GetLastError(Runtime));Lui_Pump(Runtime);}
Json Inspection(LuiRuntime* Runtime,const std::string& Name) {
    Require(Lui_BeginInspection(Runtime)==1,"Inspection grant");
    const auto* Text=Lui_GetInspectionTreeJson(Runtime);Require(Text,"Inspection snapshot");
    for(const auto& Row:Json::parse(Text)) if(Row.at("name")==Name) return Row;
    throw std::runtime_error("Missing inspected node");
}
Json StyleProperty(const Json& Row,const char* Name) {
    for(const auto& Property:Row.at("appearance").at("Properties")) if(Property.at("Property")==Name) return Property;
    throw std::runtime_error("Missing style property");
}
}
int main() {
    LuiRuntime* Runtime=nullptr;
    try {
        LuiDiagnosticPolicyV1 Policy{sizeof(Policy),1,LUI_DIAGNOSTICS_DEVELOPMENT,0};Runtime=Lui_CreateWithPolicy(&Policy);Require(Runtime,"Create");
        Recording Record;Lui_SetBackend(Runtime,{&Record,Create,Property,Parent,Arrange,Destroy});
        LuiPresentationCallbacksV1 Presentation{sizeof(Presentation),1,nullptr,Present};Require(Lui_SetPresentationCallbacks(Runtime,&Presentation)==1,"Presentation");
        Require(Lui_SetAppearanceSupportV1(Runtime,1)==1,"Appearance admission");
        Run(Runtime,R"(
            W=Instance.new('Window',{Visible=true})
            Root=Instance.new('Frame',{Parent=W,Name='Root'})
            B=Instance.new('TextButton',{Parent=Root,Name='Button',Text='Save',Size=UDim2.fromOffset(160,40)})
            L=Instance.new('TextLabel',{Parent=Root,Name='Label',Text='Title'})
            T=Instance.new('TextBox',{Parent=Root,Name='Input',Text='Synthetic text',SelectionStart=2,SelectionLength=3})
            assert(W.AppearanceProfile=='Legacy' and B.Variant=='Standard' and B.TextSize==nil)
        )");
        const int Button=Inspection(Runtime,"Button").at("id");const int Input=Inspection(Runtime,"Input").at("id");
        const int Before=Record.Styles;Run(Runtime,"B.TextSize=14");Require(Record.Styles==Before,"Default numeric assignment projected redundantly");
        Run(Runtime,"B.TextSize=14");Require(Record.Styles==Before,"Repeated value projected redundantly");
        Run(Runtime,"B:ResetStyle('TextSize'); W.AppearanceProfile='Native'");
        Require(Record.Projection[Button]["CornerRadius"].is_null(),"Native corner delegation");
        Run(Runtime,"B.CornerRadius=0");Require(Record.Projection[Button]["CornerRadius"]==0,"Explicit zero");
        Run(Runtime,"B:ResetStyle('CornerRadius')");Require(Record.Projection[Button]["CornerRadius"].is_null(),"Reset to native");
        const int Root=Inspection(Runtime,"Root").at("id");
        const int PaintBefore=Record.Styles;
        Run(Runtime,"Root.BackgroundColor3=Color3.new(0.2,0.3,0.4);Root.Opacity=0.75");
        Require(Record.Styles==PaintBefore+1 && Record.Projection[Root]["BackgroundColor3"][1]==0.3 &&
            Record.Projection[Root]["Opacity"]==0.75,"Local paint projection");
        Run(Runtime,"Root.BackgroundRole='Surface';Root:ResetStyle('Opacity')");
        Require(Record.Projection[Root]["BackgroundColor3"][1]!=0.3 && Record.Projection[Root]["Opacity"]==1,
            "Role replacement and opacity reset");
        Run(Runtime,"Root:ResetStyle('BackgroundRole');Root.TypographyRole='Title';Root.TextColor3=Color3.new(0.2,0.3,0.4)");
        Require(Record.Projection[Button]["TextColor3"][1]==0.3 && Record.Projection[Input]["TextSize"]==28,
            "Inherited style projection after local paint");
        Run(Runtime,"Root.TextRole='Accent';Root:ResetStyle('TypographyRole')");
        Require(Record.Projection[Button]["TextColor3"][1]!=0.3 && Record.Projection[Input]["TextSize"].is_null(),
            "Inherited role and typography reset");
        Run(Runtime,"Root:ResetStyle('TextRole')");
        Require(Record.Projection[Button]["TextColor3"].is_null(),"Inherited role reset");
        Run(Runtime,"W.AppearanceProfile='Legacy';W.ColorMode='Dark'");
        Require(Record.Projection[Button]["_LegacyMode"]=="Dark" && Record.Projection[Button]["CornerRadius"]==0,"Independent legacy color mode");
        Run(Runtime,"W.ColorMode='System';W.AppearanceProfile='Native'");
        Run(Runtime,R"(
            Root.TextSize=20;assert(B.TextSize==nil)
            L.TypographyRole='Title'
            B.TextRole='Accent';assert(B.TextColor3==nil and B.TextRole=='Accent')
        )");
        Require(Record.Projection[Button]["TextSize"]==20,"Inherited size");
        Require(StyleProperty(Inspection(Runtime,"Button"),"TextSize")["Source"]=="Inherited","Inherited source");
        Run(Runtime,R"(
            Theme=app:GetService('ThemeService')
            Palette={Version=1,Light={Accent=Color3.new(0.1,0.2,0.3)}}
            Theme:SetWindowTheme(W,Palette);Palette.Light.Accent=Color3.new(1,0,0)
            local Copy=Theme:GetWindowTheme(W)
            assert(Copy.Light.Accent.G==0.2 and not pcall(function() Copy.Light.Accent.G=1 end))
            assert(not pcall(function() Theme:SetWindowTheme(W,{Version=1,Light={Typo=Color3.new(0,0,0)}}) end))
            assert(not pcall(function() Theme:SetWindowTheme(W,{Version=1,['Light\0Hidden']={Accent=Color3.new(0,0,0)}}) end))
            assert(Theme:GetWindowTheme(W).Light.Accent.G==0.2)
            assert(not pcall(function() W.AppearanceProfile='Typo' end) and W.AppearanceProfile=='Native')
            assert(not pcall(function() L.Variant='Primary' end))
            assert(not pcall(function() B:ResetStyle('Size') end))
            assert(not pcall(function() B:ResetStyle('TextSize\0Hidden') end))
            B.TextColor3=Color3.new(0.5,0.5,0.5);assert(B.TextRole==nil)
            B.TextRole='Accent';assert(B.TextColor3==nil)
            W.AppearanceProfile='Portable';W.ColorMode='Light';B.Variant='Primary'
        )");
        Require(Record.Projection[Button]["TextColor3"][1]==0.2,"Theme copy/role resolution");
        Require(StyleProperty(Inspection(Runtime,"Button"),"TextColor3")["Token"]=="Accent","Token inspection");
        const int StateWrites=Record.Styles;
        Require(Lui_HoverChanged(Runtime,Button,1)==1,"Hover ingress");Lui_Pump(Runtime);
        Require(Record.Styles==StateWrites,"Hover required shared projection");
        Require(Inspection(Runtime,"Button")["appearance"]["State"]=="Hover","Hover inspection");
        Run(Runtime,"B.Enabled=false");
        const auto Disabled=Inspection(Runtime,"Button");
        Require(Disabled["appearance"]["State"]=="Disabled","Disabled state precedence");
        Require(StyleProperty(Disabled,"BackgroundColor3")["Token"]=="Surface" && StyleProperty(Disabled,"BackgroundColor3")["StateRule"]=="Disabled","Active state source inspection");
        Require(StyleProperty(Disabled,"TextColor3")["Source"]=="Local" && StyleProperty(Disabled,"TextColor3")["Token"]=="Accent","Explicit foreground state precedence");
        Run(Runtime,"B.Enabled=true");
        const int Created=Record.Created;
        Require(Lui_FocusChanged(Runtime,Input,1)==1,"Synthetic focus ingress");
        Run(Runtime,R"(
            for Index=1,20 do W.AppearanceProfile=if Index%2==0 then 'Portable' else 'Native';W.ColorMode=if Index%2==0 then 'Light' else 'Dark' end
            assert(T.Text=='Synthetic text' and T.SelectionStart==2 and T.SelectionLength==3 and T.IsFocused)
            W2=Instance.new('Window',{Visible=true,AppearanceProfile='Portable',ColorMode='Dark'})
            Clone=B:Clone();Clone.Name='Clone';Clone.Parent=W2
            assert(Clone.TextRole=='Accent' and Clone.TextColor3==nil)
        )");
        Require(Record.Created==Created+2 && Record.Destroyed==0,"Appearance recreated controls");
        Require(Inspection(Runtime,"Clone")["appearance"]["ColorMode"]=="Dark","Clone scope");
        const int Stable=Record.Styles;
        const Node* Window=Runtime->Nodes.at(Button).get();
        while(Window->ClassName!="Window") Window=Runtime->Nodes.at(Window->ParentId).get();
        Require(Lui_WindowResized(Runtime,Window->Id,640,480)==1,"Resize ingress");Lui_Pump(Runtime);
        Require(Record.Styles==Stable,"Resize resolved unchanged style");
        Require(Lui_SystemThemeChanged(Runtime,"HighContrast")==1,"Contrast ingress");Lui_Pump(Runtime);
        Require(StyleProperty(Inspection(Runtime,"Button"),"TextColor3")["Source"]=="Accessibility","Contrast precedence");
        Require(!Runtime->Nodes.at(Button)->StyleGeometry.FillsOpaqueRectangle(),"Unsafe opacity classification");
        Run(Runtime,"T.Sensitive=true");Require(!Inspection(Runtime,"Input").contains("appearance"),"Sensitive style inspection leak");
        const auto Public=Json::parse(Lui_GetPreviewTreeJson(Runtime));for(const auto& Row:Public) Require(!Row.contains("appearance"),"Ungrantable preview style leak");
        Lui_Destroy(Runtime);Runtime=nullptr;
        Runtime=Lui_Create();Require(Runtime,"Unsupported runtime");Recording Unsupported;Lui_SetBackend(Runtime,{&Unsupported,Create,Property,Parent,Arrange,Destroy});
        Require(Lui_SetPresentationCallbacks(Runtime,&Presentation)==1,"Unsupported presentation");
        Run(Runtime,"W=Instance.new('Window');assert(not app:GetService('PlatformService'):Supports('AppearanceProfiles'));assert(not pcall(function() W.AppearanceProfile='Native' end));local B=Instance.new('TextButton');assert(not pcall(function() B.FontWeight='Medium' end));B.FontWeight='Bold'");
        Lui_Destroy(Runtime);Runtime=nullptr;
        std::puts("[LUI:Appearance] Public API, provenance, identity, validation, inspection and cache checks passed");return 0;
    } catch(const std::exception& Error) {std::fprintf(stderr,"[LUI:Appearance] %s\n",Error.what());if(Runtime)Lui_Destroy(Runtime);return 1;}
}
