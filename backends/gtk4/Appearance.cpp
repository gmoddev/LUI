#include "Backend.h"
#include "Geometry.h"
#include <nlohmann/json.hpp>
#include <sstream>
#include <locale>
#include <map>

namespace Lui::Gtk {
using Json=nlohmann::json;
static void ThemeChildren(GtkWidget* Native,GtkWidget* Boundary,GtkCssProvider* Provider,bool Add) {
    std::vector<GtkWidget*> Pending{Native};
    while(!Pending.empty()) {
        auto* Widget=Pending.back();Pending.pop_back();
        auto* Context=gtk_widget_get_style_context(Widget);
        // The display's GtkSettings theme provider has SETTINGS priority. A
        // window-scoped mode must beat it while remaining below application
        // declarations and user CSS.
        if(Add) gtk_style_context_add_provider(Context,GTK_STYLE_PROVIDER(Provider),GTK_STYLE_PROVIDER_PRIORITY_SETTINGS+1);
        else gtk_style_context_remove_provider(Context,GTK_STYLE_PROVIDER(Provider));
        // LUI child Instances have independent style owners. Only traverse the
        // toolkit's internal subtree, e.g. a checkbox's label and indicator.
        if(Widget==Boundary) continue;
        for(auto* Child=gtk_widget_get_first_child(Widget);Child;Child=gtk_widget_get_next_sibling(Child)) Pending.push_back(Child);
    }
}
void Backend::RefreshAppearanceChildren(View& Target) {
    if(Target.AppearanceBase) ThemeChildren(Target.Native,Target.Container,Target.AppearanceBase,true);
}
void Backend::ApplyAppearanceMode(View& Target,const std::string& Mode,bool Enabled) {
    // Default Legacy has no per-window provider to change. Avoid querying
    // GtkSettings on every unrelated legacy style projection.
    if(!Enabled && Target.AppearanceMode.empty()) return;
    gchar* ThemeName=nullptr;g_object_get(gtk_settings_get_default(),"gtk-theme-name",&ThemeName,nullptr);
    const std::string Theme=ThemeName?ThemeName:"Adwaita";g_free(ThemeName);
    const std::string Key=!Enabled || Mode=="HighContrast"?std::string{}:Theme+":"+Mode;
    if(Key!=Target.AppearanceMode) {
        if(Target.AppearanceBase) {ThemeChildren(Target.Native,Target.Container,Target.AppearanceBase,false);g_object_unref(Target.AppearanceBase);Target.AppearanceBase=nullptr;}
        if(!Key.empty()) {
            Target.AppearanceBase=gtk_css_provider_new();
            gtk_css_provider_load_named(Target.AppearanceBase,Theme.c_str(),Mode=="Dark"?"dark":nullptr);
            ThemeChildren(Target.Native,Target.Container,Target.AppearanceBase,true);
        }
        Target.AppearanceMode=Key;
    }
}
void Backend::ApplyAppearance(View& Target,const std::string& Value,bool Window) {
    const auto Style=Json::parse(Value);
    const bool Legacy=Style.at("_Profile")=="Legacy";
    const std::string Mode=Style.at("_Mode").get<std::string>();
    const bool Contrast=Mode=="HighContrast";
    ApplyAppearanceMode(Target,Mode,!Legacy || Style.value("_RequestedMode",std::string("System"))!="System");
    gtk_widget_add_css_class(Target.Native,"lui-appearance");
    std::ostringstream Css;Css.imbue(std::locale::classic());
    auto Color=[&](const Json& Object,const char* Name,const char* Rule,double Alpha) {
        if(Contrast) return;
        const auto Found=Object.find(Name);
        if(Found!=Object.end() && Found->is_array()) Css<<Rule<<":rgba("<<(*Found)[0].get<double>()*255<<","<<(*Found)[1].get<double>()*255<<","<<(*Found)[2].get<double>()*255<<","<<Alpha<<");";
    };
    Css<<".lui-appearance {";
    if(Window) {
        Color(Style,"BackgroundColor3","background-color",1);
        if(Style.at("BackgroundColor3").is_array()) Css<<"background-image:none;";
    } else {
        const double Alpha=1-Style.at("BackgroundTransparency").get<double>();
        if(Style.value("_TransparentBackground",false) && !Contrast) Css<<"background-color:transparent;background-image:none;";
        if(!Target.Container) Color(Style,"BackgroundColor3","background-color",Alpha);
        Color(Style,"TextColor3","color",1);Color(Style,"BorderColor3","border-color",1);
        if(!Contrast && Style.at("BackgroundColor3").is_array()) Css<<"background-image:none;";
        auto Number=[&](const char* Name,const char* Rule) {
            if(Style.at(Name).is_number()) Css<<Rule<<":"<<Style.at(Name).get<double>()<<"px;";
        };
        Number("BorderSizePixel","border-width");Number("CornerRadius","border-radius");Number("TextSize","font-size");
        if(Style.at("FontFamily").is_string()) {
            const auto Family=Style.at("FontFamily").get<std::string>();
            Css<<"font-family:\""<<(Family=="System"?"sans":Family=="Monospace"?"monospace":Family)<<"\";";
        }
        static const std::map<std::string,int> Weights={{"Thin",100},{"ExtraLight",200},{"Light",300},{"Normal",400},{"Medium",500},{"Semibold",600},{"Bold",700},{"ExtraBold",800},{"Black",900}};
        if(Style.at("FontWeight").is_string()) Css<<"font-weight:"<<Weights.at(Style.at("FontWeight").get<std::string>())<<";";
        if(Style.contains("_Padding")) {const auto& Padding=Style.at("_Padding");Css<<"padding:"<<Padding[1].get<double>()<<"px "<<Padding[2].get<double>()<<"px "<<Padding[3].get<double>()<<"px "<<Padding[0].get<double>()<<"px;";}
    }
    Css<<"}";
    if(!Window && !Contrast && Style.contains("_FocusColor")) {
        Css<<".lui-appearance:focus-visible {";Color(Style,"_FocusColor","outline-color",1);Css<<"}";
    }
    if(!Window && Style.contains("_States") && !Contrast) {
        for(const auto& State:std::initializer_list<std::pair<const char*,const char*>>{{"Hover",":hover"},{"Pressed",":active"},{"Disabled",":disabled"}}) {
            Css<<".lui-appearance"<<State.second<<" {";const auto& Colors=Style.at("_States").at(State.first);
            Color(Colors,"BackgroundColor3","background-color",1-Style.at("BackgroundTransparency").get<double>());
            Color(Colors,"TextColor3","color",1);Color(Colors,"BorderColor3","border-color",1);Css<<"}";
        }
    }
    gtk_css_provider_load_from_string(Target.Style,Css.str().c_str());
    if(!Window) {
        gtk_widget_set_opacity(Target.Native,Style.at("Opacity").get<double>());
        GtkWidget* Text=GTK_IS_BUTTON(Target.Native)?gtk_button_get_child(GTK_BUTTON(Target.Native)):Target.Native;
        if(Style.at("TextXAlignment").is_string()) {
            const auto Alignment=Style.at("TextXAlignment").get<std::string>();
            const float X=Alignment=="Center"?0.5f:Alignment=="Right"?1.0f:0.0f;
            if(GTK_IS_LABEL(Text)) gtk_label_set_xalign(GTK_LABEL(Text),X);
            else if(GTK_IS_ENTRY(Target.Native)) gtk_entry_set_alignment(GTK_ENTRY(Target.Native),X);
        } else {
            if(GTK_IS_LABEL(Text)) gtk_label_set_xalign(GTK_LABEL(Text),0.5f);
            else if(GTK_IS_ENTRY(Target.Native)) gtk_entry_set_alignment(GTK_ENTRY(Target.Native),0.0f);
        }
        if(GTK_IS_LABEL(Text)) {
            gtk_label_set_wrap(GTK_LABEL(Text),Style.at("TextWrapped").is_boolean() && Style.at("TextWrapped").get<bool>());
            const auto Alignment=Style.at("TextYAlignment");
            gtk_label_set_yalign(GTK_LABEL(Text),Alignment=="Top"?0.0f:Alignment=="Bottom"?1.0f:0.5f);
        }
        if(GTK_IS_TEXT_VIEW(Target.Native)) gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(Target.Native),
            Style.at("TextWrapped").is_boolean() && Style.at("TextWrapped").get<bool>()?GTK_WRAP_WORD_CHAR:GTK_WRAP_NONE);
    }
    if(Target.Container) {
        GdkRGBA Background{0,0,0,0},Border{0,0,0,0};
        auto Channels=[&](const char* Name,GdkRGBA& Color) {const auto& Array=Style.at(Name);if(Array.is_array()) Color={static_cast<float>(Array[0].get<double>()),static_cast<float>(Array[1].get<double>()),static_cast<float>(Array[2].get<double>()),1};};
        Channels("BackgroundColor3",Background);
        if(!Window) {Channels("BorderColor3",Border);Background.alpha*=1-Style.at("BackgroundTransparency").get<double>();}
        const bool Draw=Style.at("BackgroundColor3").is_array() && !Contrast && !Legacy;
        const double Width=!Window && Style.at("BorderSizePixel").is_number()?Style.at("BorderSizePixel").get<double>():0;
        const double Radius=!Window && Style.at("CornerRadius").is_number()?Style.at("CornerRadius").get<double>():0;
        LuiGtkDecoration(Target.Container,Draw,Background,Border,Width,Radius);
    }
}
}
