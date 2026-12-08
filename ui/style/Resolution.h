#pragma once
#include <nlohmann/json.hpp>
#include <initializer_list>
#include <stdexcept>

// Shared selection primitive. Inputs are normalized/validated declarations;
// native brushes and public Lua validation remain outside this pure boundary.
namespace LuiStyle {
struct Candidate {
    const nlohmann::json* Value = nullptr;
    const char* Source = nullptr;
    const nlohmann::json* Token = nullptr;
};
inline Candidate Select(std::initializer_list<Candidate> Layers) {
    for (const auto& Layer : Layers) if (Layer.Value && Layer.Source) return Layer;
    throw std::invalid_argument("MissingFallback");
}
struct PropertyInputs {
    Candidate Accessibility, Local, Inherited, VariantState, VariantBase, ControlTheme, Platform, Legacy;
};
inline Candidate ResolveProperty(const PropertyInputs& Inputs) {
    return Select({Inputs.Accessibility,Inputs.Local,Inputs.Inherited,Inputs.VariantState,
        Inputs.VariantBase,Inputs.ControlTheme,Inputs.Platform,Inputs.Legacy});
}
inline const nlohmann::json& ResolveRole(const nlohmann::json& Tokens, const nlohmann::json& Role) {
    if (!Role.is_string() || !Tokens.contains(Role.get<std::string>())) throw std::invalid_argument("UnknownToken");
    return Tokens.at(Role.get<std::string>());
}
inline const char* ActiveState(bool Enabled, bool Pressed, bool Hover) {
    return !Enabled ? "Disabled" : Pressed ? "Pressed" : Hover ? "Hover" : "Base";
}
}
