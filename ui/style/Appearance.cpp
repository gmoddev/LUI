#include "Style.h"
#include "Resolution.h"
#include "../../runtime/internal/State.h"
#include "../../runtime/reflection/Schema.h"
#include <lua.h>
#include <lualib.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

using Json = nlohmann::json;
struct LuiAppearanceContext {
    uint64_t Revision = 0;
    std::string Profile, Mode, Density;
    Json Palette;
};
namespace LuiStyle {
static const Json Defaults = {{"AppearanceProfile","Legacy"},{"ColorMode","System"},{"Density","Comfortable"},
    {"Variant","Standard"},{"TypographyRole",nullptr},{"BackgroundRole",nullptr},{"TextRole",nullptr},{"BorderRole",nullptr}};
static const Json LegacyDefaults = {{"BackgroundColor3",nullptr},{"BackgroundTransparency",0.0},{"BorderColor3",nullptr},
    {"BorderSizePixel",0.0},{"CornerRadius",0.0},{"Opacity",1.0},{"TextColor3",nullptr},
    {"TextSize",14.0},{"FontFamily","System"},{"FontWeight","Normal"},
    {"TextWrapped",true},{"TextXAlignment","Left"},{"TextYAlignment","Top"}};
static const char* ColorNames[] = {"BackgroundColor3","TextColor3","BorderColor3"};
static const char* RoleNames[] = {"BackgroundRole","TextRole","BorderRole"};
static const char* TextNames[] = {"TextColor3","TextSize","FontFamily","FontWeight"};
static const char* Roles[] = {"WindowBackground","Surface","SurfaceRaised","BorderSubtle","TextPrimary","TextSecondary",
    "TextDisabled","Accent","TextOnAccent","Success","TextOnSuccess","Warning","TextOnWarning","Danger","TextOnDanger","FocusIndicator"};
template<size_t Count> static bool Contains(const char* const (&Names)[Count], const std::string& Name) {
    for (const char* Candidate : Names) if (Name == Candidate) return true;
    return false;
}
bool IsAppearanceProperty(const std::string& Name) {return Defaults.contains(Name);}
bool Supported(const LuiRuntime* Runtime) {
    const auto& Backend = Runtime->Backend;
    return Runtime->AppearanceSupported || !(Backend.Create || Backend.Property || Backend.Parent || Backend.Arrange || Backend.Destroy);
}
void Invalidate(LuiRuntime* Runtime) {
    if (++Runtime->AppearanceRevision == 0) {
        Runtime->AppearanceRevision = 1;
        for (auto& Pair : Runtime->Nodes) {Pair.second->StyleResolvedRevision=0; Pair.second->ResolvedAppearance.reset();}
    }
    Runtime->LayoutDirty = true;
}
void InvalidateProperty(LuiRuntime* Runtime, Node* Value, const std::string& Name) {
    // Keep this in sync with ResolveStyle's inheritance walk. Window context
    // and inherited typography can affect arbitrarily many descendants.
    if (Value->ClassName == "Window" || Contains(TextNames, Name) ||
        Name == "TextRole" || Name == "TypographyRole") {
        Invalidate(Runtime);
        return;
    }
    // Local paint and variants only change this node's projection. The
    // layout pass still propagates geometry, clipping and opacity to children.
    Value->StyleResolvedRevision = 0;
    Runtime->LayoutDirty = true;
}
static Json Authored(const Node* Value, const std::string& Name) {
    if (!Value) return nullptr;
    const auto Found = Value->StyleProperties.find(Name);
    return Found == Value->StyleProperties.end() ? Json(nullptr) : Json::parse(Found->second);
}
static std::string Setting(const Node* Value, const char* Name) {
    const Json Literal = Authored(Value, Name);
    return Literal.is_string() ? Literal.get<std::string>() : Defaults[Name].get<std::string>();
}
static int ColorIndex(const std::string& Name) {
    for (int Index=0; Index<3; ++Index) if (Name==ColorNames[Index] || Name==RoleNames[Index]) return Index;
    return -1;
}
bool SetAppearance(lua_State* State, LuiRuntime* Runtime, Node* Value, const std::string& Name, int Index) {
    if (!Defaults.contains(Name)) return false;
    Json Property = nullptr;
    const bool Nullable = Name=="TypographyRole" || Contains(RoleNames,Name);
    if (!(Nullable && lua_isnil(State,Index))) {
        if (lua_type(State,Index)!=LUA_TSTRING) luaL_error(State,"[LUI:Appearance] Expected string");
        size_t Length=0; const char* Text=lua_tolstring(State,Index,&Length);
        const std::string Parsed(Text,Length); bool Valid=false;
        if (Name=="AppearanceProfile") Valid=Parsed=="Legacy" || Parsed=="Native" || Parsed=="Portable";
        else if (Name=="ColorMode") Valid=Parsed=="System" || Parsed=="Light" || Parsed=="Dark";
        else if (Name=="Density") Valid=Parsed=="Comfortable" || Parsed=="Compact";
        else if (Name=="Variant") Valid=Parsed=="Standard" || (Value->ClassName=="TextButton" &&
            (Parsed=="Primary" || Parsed=="Secondary" || Parsed=="Destructive" || Parsed=="Ghost" || Parsed=="Outline"));
        else if (Name=="TypographyRole") Valid=Parsed=="Display" || Parsed=="Title" || Parsed=="Subtitle" || Parsed=="Body" || Parsed=="Caption" || Parsed=="Code";
        else Valid=Contains(Roles,Parsed);
        if (!Valid) luaL_error(State,"[LUI:Appearance] Invalid value");
        Property=Parsed;
    }
    if (!Supported(Runtime) && !(Name=="AppearanceProfile" && Property=="Legacy"))
        luaL_error(State,"[LUI:Appearance] Unsupported backend");
    bool Changed=false; const int Color=ColorIndex(Name);
    if (Color>=0) Changed=Value->StyleProperties.erase(ColorNames[Color])!=0;
    const std::string Encoded=Property.dump(); const auto Found=Value->StyleProperties.find(Name);
    Changed |= Found==Value->StyleProperties.end() || Found->second!=Encoded;
    if (Changed) {Value->StyleProperties[Name]=Encoded; InvalidateProperty(Runtime,Value,Name);}
    return true;
}
bool PushAppearance(lua_State* State, const Node* Value, const std::string& Name) {
    if (!Defaults.contains(Name)) return false;
    const auto Found=Value->StyleProperties.find(Name);
    const Json Property=Found==Value->StyleProperties.end()?Defaults[Name]:Json::parse(Found->second);
    if (Property.is_null()) lua_pushnil(State); else lua_pushstring(State,Property.get_ref<const std::string&>().c_str());
    return true;
}
bool Reset(lua_State* State, LuiRuntime* Runtime, Node* Value, const std::string& Name) {
    if (!LegacyDefaults.contains(Name) && Name!="Variant" && Name!="TypographyRole" && !Contains(RoleNames,Name))
        luaL_error(State,"[LUI:Appearance] Invalid reset property");
    bool Changed=Value->StyleProperties.erase(Name)!=0; const int Color=ColorIndex(Name);
    if (Color>=0) {Changed|=Value->StyleProperties.erase(ColorNames[Color])!=0; Changed|=Value->StyleProperties.erase(RoleNames[Color])!=0;}
    if (Changed) InvalidateProperty(Runtime,Value,Name);
    return Changed;
}
static void Plain(lua_State* State,int Index) {
    if (lua_type(State,Index)!=LUA_TTABLE || lua_getmetatable(State,Index)) luaL_error(State,"[LUI:Theme] Expected plain table");
}
static std::string ThemeKey(lua_State* State,int Index) {
    if(lua_type(State,Index)!=LUA_TSTRING) luaL_error(State,"[LUI:Theme] Invalid key");
    size_t Length=0;const char* Text=lua_tolstring(State,Index,&Length);
    if(Length>32 || std::memchr(Text,0,Length)) luaL_error(State,"[LUI:Theme] Invalid key");
    return std::string(Text,Length);
}
static Json ReadColor(lua_State* State,int Index) {
    Plain(State,Index); Index=lua_absindex(State,Index); Json Color=Json::array();
    // Fixed three-field traversal refuses extra/cyclic values without recursion.
    unsigned Count=0; lua_pushnil(State);
    while (lua_next(State,Index)) {
        if (lua_type(State,-2)!=LUA_TSTRING) luaL_error(State,"[LUI:Theme] Invalid color key");
        const std::string Key=ThemeKey(State,-2);
        if (Key!="R" && Key!="G" && Key!="B") luaL_error(State,"[LUI:Theme] Invalid color key");
        ++Count; lua_pop(State,1);
    }
    if (Count!=3) luaL_error(State,"[LUI:Theme] Expected Color3");
    for (const char* Field:{"R","G","B"}) {
        lua_pushstring(State,Field); lua_rawget(State,Index);
        if (lua_type(State,-1)!=LUA_TNUMBER) luaL_error(State,"[LUI:Theme] Expected color channel");
        const double Channel=lua_tonumber(State,-1); lua_pop(State,1);
        if (!std::isfinite(Channel) || Channel<0 || Channel>1) luaL_error(State,"[LUI:Theme] Invalid color channel");
        Color.push_back(Channel);
    }
    return Color;
}
void SetTheme(lua_State* State,LuiRuntime* Runtime,Node* Window,int Index) {
    if (!Supported(Runtime)) luaL_error(State,"[LUI:Theme] Unsupported backend");
    Json Theme=nullptr; Index=lua_absindex(State,Index);
    if (!lua_isnil(State,Index)) {
        Plain(State,Index); Theme=Json::object(); lua_pushnil(State);
        while (lua_next(State,Index)) {
            if (lua_type(State,-2)!=LUA_TSTRING) luaL_error(State,"[LUI:Theme] Unknown key");
            const std::string Key=ThemeKey(State,-2);
            if (Key=="Version") {
                if (lua_type(State,-1)!=LUA_TNUMBER || lua_tonumber(State,-1)!=1) luaL_error(State,"[LUI:Theme] Unsupported version");
                Theme[Key]=1;
            } else if (Key=="Light" || Key=="Dark") {
                Plain(State,-1); const int MapIndex=lua_absindex(State,-1); Json Map=Json::object(); lua_pushnil(State);
                while (lua_next(State,MapIndex)) {
                    if (lua_type(State,-2)!=LUA_TSTRING) luaL_error(State,"[LUI:Theme] Invalid role");
                    const std::string Role=ThemeKey(State,-2);
                    if (!Contains(Roles,Role)) luaL_error(State,"[LUI:Theme] Unknown role");
                    Map[Role]=ReadColor(State,-1); lua_pop(State,1);
                }
                Theme[Key]=std::move(Map);
            } else luaL_error(State,"[LUI:Theme] Unknown key");
            lua_pop(State,1);
        }
        if (!Theme.contains("Version")) luaL_error(State,"[LUI:Theme] Missing version");
    }
    const std::string Encoded=Theme.is_null()?std::string{}:Theme.dump();
    if (Window->AppearanceTheme!=Encoded) {Window->AppearanceTheme=Encoded; Invalidate(Runtime);}
}
void PushTheme(lua_State* State,const Node* Window) {
    if (Window->AppearanceTheme.empty()) {lua_pushnil(State); return;}
    const auto Theme=Json::parse(Window->AppearanceTheme); lua_newtable(State);
    lua_pushinteger(State,1); lua_setfield(State,-2,"Version");
    for (const char* Mode:{"Light","Dark"}) if (Theme.contains(Mode)) {
        lua_newtable(State);
        for (auto Item=Theme[Mode].begin();Item!=Theme[Mode].end();++Item) {
            lua_newtable(State);
            for (int Index=0;Index<3;++Index) {lua_pushnumber(State,Item.value()[Index].get<double>());lua_setfield(State,-2,Index==0?"R":Index==1?"G":"B");}
            lua_setreadonly(State,-1,true); lua_setfield(State,-2,Item.key().c_str());
        }
        lua_setreadonly(State,-1,true); lua_setfield(State,-2,Mode);
    }
    lua_setreadonly(State,-1,true);
}
static Json Rgb(unsigned Value) {return Json::array({((Value>>16)&255)/255.0,((Value>>8)&255)/255.0,(Value&255)/255.0});}
static const Json& Palette(bool Dark) {
    static const Json Light={{"WindowBackground",Rgb(0xF5F6F8)},{"Surface",Rgb(0xFFFFFF)},{"SurfaceRaised",Rgb(0xE8EBF0)},
        {"BorderSubtle",Rgb(0x697586)},{"TextPrimary",Rgb(0x17212F)},{"TextSecondary",Rgb(0x465569)},{"TextDisabled",Rgb(0x657184)},
        {"Accent",Rgb(0x155DA8)},{"TextOnAccent",Rgb(0xFFFFFF)},{"Success",Rgb(0x17653C)},{"TextOnSuccess",Rgb(0xFFFFFF)},
        {"Warning",Rgb(0x785000)},{"TextOnWarning",Rgb(0xFFFFFF)},{"Danger",Rgb(0xA92332)},{"TextOnDanger",Rgb(0xFFFFFF)},{"FocusIndicator",Rgb(0x155DA8)}};
    static const Json DarkPalette={{"WindowBackground",Rgb(0x171B22)},{"Surface",Rgb(0x222833)},{"SurfaceRaised",Rgb(0x303A48)},
        {"BorderSubtle",Rgb(0x8996A8)},{"TextPrimary",Rgb(0xF2F5FA)},{"TextSecondary",Rgb(0xBAC6D6)},{"TextDisabled",Rgb(0xA0ADBF)},
        {"Accent",Rgb(0x8EC5FF)},{"TextOnAccent",Rgb(0x10253C)},{"Success",Rgb(0x82D5A7)},{"TextOnSuccess",Rgb(0x102A1D)},
        {"Warning",Rgb(0xF2CE80)},{"TextOnWarning",Rgb(0x302200)},{"Danger",Rgb(0xFFA6AF)},{"TextOnDanger",Rgb(0x3A1018)},{"FocusIndicator",Rgb(0x8EC5FF)}};
    return Dark?DarkPalette:Light;
}
static Node* Parent(LuiRuntime* Runtime,const Node* Value) {return Value->ParentId?Runtime->Nodes.at(Value->ParentId).get():nullptr;}
static const LuiAppearanceContext& Context(LuiRuntime* Runtime,const Node* Value,LuiAppearanceContext& Detached) {
    Node* Window=nullptr;
    for (auto* Cursor=const_cast<Node*>(Value);Cursor;Cursor=Parent(Runtime,Cursor)) if (Cursor->ClassName=="Window") {Window=Cursor;break;}
    if (Window && Window->ResolvedAppearance && Window->ResolvedAppearance->Revision==Runtime->AppearanceRevision) return *Window->ResolvedAppearance;
    auto& Result=Detached; Result.Revision=Runtime->AppearanceRevision;
    Result.Profile=Setting(Window,"AppearanceProfile");Result.Mode=Setting(Window,"ColorMode");Result.Density=Setting(Window,"Density");
    if (Runtime->CurrentTheme=="HighContrast") Result.Mode="HighContrast";
    else if (Result.Mode=="System") Result.Mode=Runtime->CurrentTheme;
    if (Window && !Window->AppearanceTheme.empty()) {
        const auto Theme=Json::parse(Window->AppearanceTheme);
        if (Theme.contains(Result.Mode)) {
            Result.Palette=Palette(Result.Mode=="Dark");
            for (auto Item=Theme[Result.Mode].begin();Item!=Theme[Result.Mode].end();++Item) Result.Palette[Item.key()]=Item.value();
        }
    }
    if (Window) {Window->ResolvedAppearance=std::make_shared<LuiAppearanceContext>(Result);return *Window->ResolvedAppearance;}
    return Result;
}
static Json Typography(const Json& Role) {
    if (!Role.is_string()) return Json::object();
    const std::string Name=Role.get<std::string>();
    const double Size=Name=="Display"?36:Name=="Title"?28:Name=="Subtitle"?20:Name=="Caption"?12:14;
    return {{"TextSize",Size},{"FontWeight",Name=="Display" || Name=="Title" || Name=="Subtitle"?"Semibold":"Normal"},{"FontFamily",Name=="Code"?"Monospace":"System"}};
}
struct Resolution {Json Values,Sources,States,StateSources;};
static Resolution ResolveStyle(LuiRuntime* Runtime,const Node* Value,const LuiAppearanceContext& Context,bool Inspect) {
    Resolution Result;auto& Style=Result.Values;auto& Sources=Result.Sources;Style=LegacyDefaults;
    const bool Legacy=Context.Profile=="Legacy";
    const auto& Palette=Context.Palette.is_null()?LuiStyle::Palette(Context.Mode=="Dark"):Context.Palette;
    auto Source=[&](const std::string& Name,const char* Origin,const Json& Token=nullptr) {
        if (Inspect) {Sources[Name]={{"Source",Origin}};if (!Token.is_null()) Sources[Name]["Token"]=Token;}
    };
    for (auto Item=Style.begin();Item!=Style.end();++Item) Source(Item.key(),"LegacyDefault");
    if (!Legacy) {
        for (const char* Name:{"BorderSizePixel","CornerRadius","TextSize","FontFamily","FontWeight","TextWrapped","TextXAlignment","TextYAlignment"}) {
            Style[Name]=nullptr;Source(Name,"Platform");
        }
        for (const char* Name:ColorNames) Source(Name,"Platform");
        const bool Slice=Value->ClassName=="TextButton" || Value->ClassName=="TextLabel" || Value->ClassName=="TextBox";
        const std::string Variant=Setting(Value,"Variant");
        auto Token=[&](const char* Name,const char* Role) {Style[Name]=Palette[Role];Source(Name,"Theme",Role);};
        if (Context.Profile=="Portable" && Slice) {
            for (const char* Name:{"TextSize","FontFamily","FontWeight","TextWrapped","TextXAlignment","TextYAlignment"}) {Style[Name]=LegacyDefaults[Name];Source(Name,"Theme");}
            Token("TextColor3","TextPrimary");
            if (Value->ClassName!="TextLabel") {
                Style["CornerRadius"]=6.0;Style["BorderSizePixel"]=1.0;Source("CornerRadius","Theme");Source("BorderSizePixel","Theme");
                Token("BackgroundColor3",Value->ClassName=="TextBox"?"Surface":"SurfaceRaised");Token("BorderColor3","BorderSubtle");
                Style["TextYAlignment"]="Center";
                Style["_Padding"]=Context.Density=="Compact"?Json::array({8.0,3.0,8.0,3.0}):Json::array({12.0,6.0,12.0,6.0});
            }
            if (Value->ClassName=="TextButton") {Style["FontWeight"]="Medium";Style["TextXAlignment"]="Center";}
        }
        if (Value->ClassName=="TextButton" && Variant!="Standard") {
            Token("BackgroundColor3",Variant=="Primary"?"Accent":Variant=="Destructive"?"Danger":"SurfaceRaised");
            Token("TextColor3",Variant=="Primary"?"TextOnAccent":Variant=="Destructive"?"TextOnDanger":"TextPrimary");
            Token("BorderColor3",Variant=="Outline"?"Accent":"BorderSubtle");
            if (Variant=="Ghost" || Variant=="Outline") {Style["BackgroundColor3"]=nullptr;Style["BorderSizePixel"]=Variant=="Ghost"?0.0:1.0;Source("BorderSizePixel","Theme");}
        }
        if (Context.Profile=="Native" && Context.Density=="Compact" && Slice && Value->ClassName!="TextLabel") Style["_Padding"]=Json::array({8.0,3.0,8.0,3.0});
    }
    for (auto Item=LegacyDefaults.begin();Item!=LegacyDefaults.end();++Item) {
        const std::string Name=Item.key();const int Color=ColorIndex(Name);const bool Inherits=Contains(TextNames,Name);
        PropertyInputs Inputs;Inputs.Legacy={&Style[Name],"LegacyDefault"};
        Json LocalValue,InheritedValue,Token;
        for (const Node* Ancestor=Value;Ancestor;Ancestor=Inherits?Parent(Runtime,Ancestor):nullptr) {
            Json Declaration=Authored(Ancestor,Name);
            const char* Origin=Ancestor==Value?"Local":"Inherited";
            if(Declaration.is_null() && Color>=0) {
                Token=Authored(Ancestor,RoleNames[Color]);
                if(Token.is_string()) Declaration=ResolveRole(Palette,Token);
            }
            if(Declaration.is_null() && Inherits && Name!="TextColor3") {
                Token=Authored(Ancestor,"TypographyRole");
                if(Token.is_string()) {
                    const auto Fonts=Typography(Token);
                    if(Fonts.contains(Name)) {Declaration=Fonts[Name];Origin=Ancestor==Value?"Theme":"Inherited";}
                }
            }
            if(!Declaration.is_null()) {
                if(Ancestor==Value) {LocalValue=std::move(Declaration);Inputs.Local={&LocalValue,Origin,Token.is_string()?&Token:nullptr};}
                else {InheritedValue=std::move(Declaration);Inputs.Inherited={&InheritedValue,Origin,Token.is_string()?&Token:nullptr};}
                break;
            }
            Token=nullptr;
        }
        const auto Selected=ResolveProperty(Inputs);
        if(Selected.Value!=&Style[Name]) {
            Style[Name]=*Selected.Value;
            Source(Name,Selected.Source,Selected.Token?*Selected.Token:Json(nullptr));
        }
    }
    if (!Legacy && Value->ClassName=="TextButton") {
        Result.States=Json::object();
        for (const char* State:{"Base","Hover","Pressed","Disabled"}) {
            Json Colors=Json::object();for (const char* Name:ColorNames) Colors[Name]=Style[Name];
            const bool Themed=Context.Profile=="Portable" || Setting(Value,"Variant")!="Standard";
            if (Themed && std::strcmp(State,"Base")!=0) for (const char* Name:ColorNames) {
                const int Index=ColorIndex(Name);bool Explicit=!Authored(Value,Name).is_null() || !Authored(Value,RoleNames[Index]).is_null();
                if (Index==1) for (const Node* Ancestor=Parent(Runtime,Value);Ancestor && !Explicit;Ancestor=Parent(Runtime,Ancestor))
                    Explicit=!Authored(Ancestor,Name).is_null() || !Authored(Ancestor,RoleNames[Index]).is_null();
                if (Explicit) continue;
                if (std::strcmp(State,"Disabled")==0) {
                    const char* Role=Index==1?"TextDisabled":Index==0?"Surface":"BorderSubtle";
                    Colors[Name]=Palette[Role];
                    if(Inspect) Result.StateSources[State][Name]={{"Source","Theme"},{"Token",Role},{"StateRule",State}};
                }
                else if (Index==0) {
                    if (Colors[Name].is_null()) Colors[Name]=Palette["SurfaceRaised"];
                    const double Factor=std::strcmp(State,"Pressed")==0?0.82:Context.Mode=="Dark"?1.12:0.94;
                    for (auto& Channel:Colors[Name]) Channel=std::min(1.0,Channel.get<double>()*Factor);
                    if(Inspect) {Result.StateSources[State][Name]=Sources[Name];Result.StateSources[State][Name]["StateRule"]=State;}
                }
            }
            Result.States[State]=std::move(Colors);
        }
        const std::string Variant=Setting(Value,"Variant");
        if((Variant=="Ghost" || Variant=="Outline") && Authored(Value,"BackgroundColor3").is_null() && Authored(Value,"BackgroundRole").is_null())
            Style["_TransparentBackground"]=true;
    }
    Style["HighContrast"]=Context.Mode=="HighContrast";
    if(Legacy) {
        for(const Node* Ancestor=Value;Ancestor;Ancestor=Parent(Runtime,Ancestor)) if(Ancestor->ClassName=="Window") {
            if(Setting(Ancestor,"ColorMode")!="System") Style["_LegacyMode"]=Context.Mode;
            break;
        }
    }
    if (!Legacy) {Style["_Profile"]=Context.Profile;Style["_Mode"]=Context.Mode;Style["_Density"]=Context.Density;Style["_Variant"]=Setting(Value,"Variant");
        if(Context.Profile=="Portable") Style["_FocusColor"]=Palette["FocusIndicator"];
        if (!Result.States.is_null()) Style["_States"]=Result.States;}
    if (Context.Mode=="HighContrast") for (const char* Name:ColorNames) Source(Name,"Accessibility");
    return Result;
}
std::string Resolve(LuiRuntime* Runtime,Node* Value) {
    LuiAppearanceContext Detached;const auto& Appearance=Context(Runtime,Value,Detached);
    if (Value->ClassName=="Window") {
        if (Appearance.Profile=="Legacy" && Setting(Value,"ColorMode")=="System" && Value->StyleProjection.empty()) return {};
        return Json{{"_Profile",Appearance.Profile},{"_Mode",Appearance.Mode},{"_Density",Appearance.Density},
            {"_RequestedMode",Setting(Value,"ColorMode")},
            {"BackgroundColor3",Appearance.Profile=="Portable" && Appearance.Mode!="HighContrast"?(Appearance.Palette.is_null()?Palette(Appearance.Mode=="Dark"):Appearance.Palette)["WindowBackground"]:Json(nullptr)}}.dump();
    }
    const auto Result=ResolveStyle(Runtime,Value,Appearance,false);const auto& Style=Result.Values;auto& Geometry=Value->StyleGeometry;
    auto Zero=[&](const char* Name) {return Style[Name].is_number() && Style[Name].get<double>()==0;};
    if (Appearance.Profile=="Legacy") {
        auto LocalNumber=[&](const char* Name) {const auto Found=Value->StyleProperties.find(Name);return Found==Value->StyleProperties.end()?LegacyDefaults[Name].get<double>():Json::parse(Found->second).get<double>();};
        Geometry.Set(StyleGeometryValue::Background,!Authored(Value,"BackgroundColor3").is_null());
        Geometry.Set(StyleGeometryValue::SquareCorners,LocalNumber("CornerRadius")==0);
        Geometry.Set(StyleGeometryValue::NoBorder,LocalNumber("BorderSizePixel")==0);
    } else {
        Geometry.Set(StyleGeometryValue::Background,Style["BackgroundColor3"].is_array() && Appearance.Mode!="HighContrast");
        Geometry.Set(StyleGeometryValue::SquareCorners,Zero("CornerRadius"));Geometry.Set(StyleGeometryValue::NoBorder,Zero("BorderSizePixel"));
    }
    Geometry.Set(StyleGeometryValue::NoTransparency,Zero("BackgroundTransparency"));
    Geometry.Set(StyleGeometryValue::VisibleOpacity,Style["Opacity"].get<double>()>0);
    Geometry.Set(StyleGeometryValue::UnitOpacity,Style["Opacity"].get<double>()==1);
    return Style.dump();
}
std::string Inspect(LuiRuntime* Runtime,const Node* Value) {
    LuiAppearanceContext Detached;const auto& Appearance=Context(Runtime,Value,Detached);
    if(Value->ClassName=="Window") return Json{{"Profile",Appearance.Profile},{"ColorMode",Appearance.Mode},
        {"RequestedColorMode",Setting(Value,"ColorMode")},{"Density",Appearance.Density},{"Properties",Json::array()}}.dump();
    if (!LuiSchema::IsA(Value->ClassName,"GuiObject")) return "null";
    auto Result=ResolveStyle(Runtime,Value,Appearance,true);Json Properties=Json::array();
    const bool Pressed=!Value->ActivePointers.empty() || Value->ActiveKeys.count("Space") || Value->ActiveKeys.count("Enter");
    const std::string State=ActiveState(Value->Enabled,Pressed,Value->IsHovered);
    for (auto Item=LegacyDefaults.begin();Item!=LegacyDefaults.end();++Item) {
        const std::string Name=Item.key();auto Property=Result.Sources[Name];Property["Property"]=Name;Property["AuthoredValue"]=Authored(Value,Name);
        const int Index=ColorIndex(Name);
        if(Appearance.Mode!="HighContrast" && Result.StateSources.contains(State) && Result.StateSources[State].contains(Name)) {
            for(auto Field=Result.StateSources[State][Name].begin();Field!=Result.StateSources[State][Name].end();++Field) Property[Field.key()]=Field.value();
        }
        if (Index>=0 && !Authored(Value,RoleNames[Index]).is_null()) Property["AuthoredValue"]={{"Role",Authored(Value,RoleNames[Index])}};
        const Json& Effective=Index>=0 && Result.States.is_object()?Result.States[State][Name]:Result.Values[Name];
        Property["ResolvedValue"]=Appearance.Mode=="HighContrast" && Index>=0?Json(Index==0?"SystemSurface":"SystemText"):Effective;
        Properties.push_back(std::move(Property));
    }
    return Json{{"Profile",Appearance.Profile},{"ColorMode",Appearance.Mode},{"Density",Appearance.Density},{"Variant",Setting(Value,"Variant")},
        {"State",State},{"Focused",Value->IsFocused},{"Enabled",Value->Enabled},{"Properties",Properties},{"NativeStates",Appearance.Mode=="HighContrast"?Json(nullptr):Result.States}}.dump();
}
}
