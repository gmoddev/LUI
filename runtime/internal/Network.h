#pragma once

#include <cstddef>

struct LuiRuntime;
struct LuiTlsOptionsV1;
struct lua_State;

void RegisterNetworkTypes(lua_State* State);
void PushNetworkService(lua_State* State);
void PushHttpService(lua_State* State);
void PushWebSocketService(lua_State* State);
int GetWebSocketJsonDecoder(lua_State* State);
bool IsWebSocketJsonDecoder(lua_State* State, int Index);
int DecodeWebSocketMessage(lua_State* State, const char* Data, std::size_t Length, bool Binary);
void PushHttpServerService(lua_State* State);
bool NetworkTaskReady(LuiRuntime* Runtime, int Reference);
bool CompleteNetworkTask(LuiRuntime* Runtime, int Reference, lua_State* Thread, int Status);
int DrainNetworkCompletions(LuiRuntime* Runtime);
void CloseNetwork(LuiRuntime* Runtime);
bool NetworkHasPendingWork(LuiRuntime* Runtime);
int ConfigureNetworkTls(LuiRuntime* Runtime, const LuiTlsOptionsV1* Options);
