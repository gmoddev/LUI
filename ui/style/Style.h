#pragma once
#include <string>
struct lua_State;
struct LuiRuntime;
struct Node;
namespace LuiStyle {
void Register(lua_State* State);
bool IsProperty(const std::string& Name);
bool Set(lua_State* State, LuiRuntime* Runtime, Node* Value, const std::string& Name, int Index);
bool Push(lua_State* State, const Node* Value, const std::string& Name);
void Project(LuiRuntime* Runtime, Node* Value);
void Invalidate(LuiRuntime* Runtime);
void InvalidateProperty(LuiRuntime* Runtime, Node* Value, const std::string& Name);
bool Supported(const LuiRuntime* Runtime);
bool Reset(lua_State* State, LuiRuntime* Runtime, Node* Value, const std::string& Name);
void SetTheme(lua_State* State, LuiRuntime* Runtime, Node* Window, int Index);
void PushTheme(lua_State* State, const Node* Window);
std::string Inspect(LuiRuntime* Runtime, const Node* Value);
bool SetAppearance(lua_State* State, LuiRuntime* Runtime, Node* Value, const std::string& Name, int Index);
bool PushAppearance(lua_State* State, const Node* Value, const std::string& Name);
bool IsAppearanceProperty(const std::string& Name);
std::string Resolve(LuiRuntime* Runtime, Node* Value);
}
