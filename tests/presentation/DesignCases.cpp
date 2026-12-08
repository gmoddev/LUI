#include "../../ui/style/Resolution.h"
#include <fstream>
#include <iostream>
#include <set>
#include <string>
using Json=nlohmann::json;
namespace {
Json Run(Json Input) {
    const std::string Profile=Input.at("Profile"),Property=Input.at("Property");
    if(Profile!="Legacy" && Profile!="Native" && Profile!="Portable") throw std::invalid_argument("InvalidProfile");
    const bool Color=Property=="BackgroundColor3" || Property=="TextColor3" || Property=="BorderColor3";
    if(Color && Input.value("HighContrast",false)) {
        if(!Input.contains("SystemColor")) throw std::invalid_argument("MissingSystemColor");
        LuiStyle::PropertyInputs Inputs;Inputs.Accessibility={&Input["SystemColor"],"Accessibility"};
        const auto Selected=LuiStyle::ResolveProperty(Inputs);
        return {{"Value",*Selected.Value},{"Source",Selected.Source}};
    }
    auto Declaration=[&](const Json& Value,const std::string& Source) {
        if(Value.at("Kind")=="Literal") return Json{{"Value",Value.at("Value")},{"Source",Source+".Literal"}};
        if(Value.at("Kind")!="Role") throw std::invalid_argument("InvalidDeclaration");
        const auto& Tokens=Input.contains("Tokens")?Input.at("Tokens"):Json::object();
        return Json{{"Value",LuiStyle::ResolveRole(Tokens,Value.at("Value"))},{"Source",Source+".Role"},{"Token",Value.at("Value")}};
    };
    Json Local=nullptr,Inherited=nullptr,Themed=nullptr,Platform=nullptr,Fallback=nullptr;
    if(Input.contains("Local")) Local=Declaration(Input["Local"],"Local");
    if(Property=="TextColor3" || Property=="TextSize" || Property=="FontFamily" || Property=="FontWeight") {
        for(const auto& Ancestor:Input.value("Ancestors",Json::array())) if(Ancestor.contains(Property)) {Inherited=Declaration(Ancestor[Property],"Inherited");break;}
    }
    if(Profile!="Legacy") {
        const auto State=Input.value("State",Json::object());
        const std::string Active=LuiStyle::ActiveState(State.value("Enabled",true),State.value("Pressed",false),State.value("Hover",false));
        const auto Variant=Input.value("Variant",Json::object());
        for(const auto& Layer:std::initializer_list<std::pair<Json,std::string>>{
            {Variant.value(Active,Json::object()),"Theme.Variant."+Active},
            {Variant.value("Base",Json::object()),"Theme.Variant.Base"},
            {Input.value("ControlTheme",Json::object()),"Theme.Control"}})
            if(Themed.is_null() && Layer.first.contains(Property)) Themed=Declaration(Layer.first[Property],Layer.second);
        if(Profile=="Native" && Input.value("PlatformAvailable",false)) Platform={{"Value",nullptr},{"Source","Platform"},{"Apply","ClearLocalValue"}};
    }
    const auto Defaults=Input.value("LegacyDefaults",Json::object());
    if(Defaults.contains(Property)) Fallback={{"Value",Defaults[Property]},{"Source","LegacyDefault"}};
    LuiStyle::PropertyInputs Inputs;
    Inputs.Local={Local.is_null()?nullptr:&Local,"Local"};Inputs.Inherited={Inherited.is_null()?nullptr:&Inherited,"Inherited"};
    Inputs.ControlTheme={Themed.is_null()?nullptr:&Themed,"Theme"};Inputs.Platform={Platform.is_null()?nullptr:&Platform,"Platform"};
    Inputs.Legacy={Fallback.is_null()?nullptr:&Fallback,"LegacyDefault"};
    const auto Selected=LuiStyle::ResolveProperty(Inputs);
    return *Selected.Value;
}
}
int main(int Count,char** Arguments) {
    try {
        if(Count!=2) return 2;
        std::ifstream File(Arguments[1]);Json Data;File>>Data;
        std::set<std::string> Seen;
        for(const auto& Case:Data.at("Cases")) {
            const std::string Id=Case.at("Id");if(!Seen.insert(Id).second) throw std::runtime_error("Duplicate case");
            auto Input=Case.at("Input");if(Case.value("Operation","")=="ResetStyle") Input.erase("Local");
            try {
                const auto Actual=Run(Input);
                if(Case.contains("Error") || Actual!=Case.at("Expected")) throw std::runtime_error(Id+": "+Actual.dump());
            } catch(const std::invalid_argument& Error) {if(!Case.contains("Error") || Case.at("Error")!=Error.what()) throw;}
        }
        std::cout<<"[LUI:AppearanceDesign] "<<Seen.size()<<" shared selection cases passed\n";return 0;
    } catch(const std::exception& Error) {std::cerr<<"[LUI:AppearanceDesign] "<<Error.what()<<'\n';return 1;}
}
