#include "Network.h"
#include "lua.h"
#include "lualib.h"
#include "lgc.h"
#include "Luau/Common.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <windows.h>

static void Check(bool Value, const char* Reason) {
    if (!Value) {
        std::fprintf(stderr, "[Discord:Decoder] %s\n", Reason);
        std::_Exit(2);
    }
}
static int Receive(lua_State* State) {
    size_t Length;
    const char* Data = lua_tolstring(State, 1, &Length);
    return DecodeWebSocketMessage(State, Data, Length, false);
}
static int Read(lua_State* State, const std::string& Message, bool Combined) {
    if (Combined) {
        lua_pushcfunction(State, Receive, "Receive");
        lua_pushlstring(State, Message.data(), Message.size());
        lua_pushvalue(State, 4);
        return lua_pcall(State, 2, 1, 0);
    }
    lua_pushvalue(State, 4);
    lua_pushlstring(State, Message.data(), Message.size());
    return lua_pcall(State, 1, 1, 0);
}
static void Marker(lua_State* State, int Kind) {
    Check(lua_getmetatable(State, -1) && lua_rawequal(State, -1, Kind), "marker");
    lua_pop(State, 1);
}
static void Verify(lua_State* State, int Index, const std::string& Key) {
    const int Base = lua_gettop(State);
    lua_pushvalue(State, Index);
    Marker(State, 3);
    lua_getfield(State, -1, Key.c_str());
    Marker(State, 2);
    lua_rawgeti(State, -1, 1);
    Check(lua_rawequal(State, 1, -1), "null");
    lua_pop(State, 1);
    lua_rawgeti(State, -1, 2);
    Marker(State, 3);
    lua_getfield(State, -1, "v");
    Check(lua_isstring(State, -1) && Key == lua_tostring(State, -1), "value");
    lua_settop(State, Base);
}
int main() {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    Luau::assertHandler() = [](const char* E, const char* File, int L, const char*) -> int {
        std::fprintf(stderr, "[Discord:VM] %s %d %s\n", File, L, E);
        std::_Exit(3);
    };
    lua_State* State = luaL_newstate();
    Check(State && lua_checkstack(State, 256), "state");
    for (int K = 0; K < 3; ++K) { lua_newtable(State); lua_setreadonly(State, -1, true); }
    lua_pushcfunction(State, GetWebSocketJsonDecoder, "Bind");
    lua_pushnil(State);
    for (int K = 1; K <= 3; ++K) lua_pushvalue(State, K);
    Check(lua_pcall(State, 4, 1, 0) == LUA_OK, "binding");
    // Stack slots 1 to 3 hold the markers, slot 4 the decoder. Keep the prior
    // result at 5 while decoding a new tree, then validate both after a GC step.
    std::string Last;
    lua_pushnil(State);
    for (int K = 0; K < 1024; ++K) {
        const auto Key = "k" + std::to_string(100000 + K) + "z";
        auto Body = "{\"" + Key + "\":[null,{\"v\":\"" + Key + "\"},[],false]";
        for (int I = 0; I < 1 + (K * 37) % 52; ++I)
            Body += ", \"f" + std::to_string(10000 + K * 53 + I) + "z\":" + std::to_string(I);
        Check(Read(State, Body + "}", K % 2) == LUA_OK, "decode");
        lua_gc(State, LUA_GCSTEP, 1);
        if (K % 7 == 0) lua_gc(State, LUA_GCCOLLECT, 0);
        if (!Last.empty()) Verify(State, 5, Last);
        Verify(State, 6, Key);
        lua_replace(State, 5);
        Last = Key;
        Check(Read(State, Body + ",\"\\u006b" + Key.substr(1) + "\":", !(K % 2)) == LUA_ERRRUN, "invalid");
        Check(std::string(lua_tostring(State, -1)) == "[LUI:Json] DuplicateKey", "duplicate");
        lua_pop(State, 1);
        if (K % 8 == 0) {
            std::string Nested = "\"\\ud83d\\ude80\"";
            for (int I = 0; I < 63; ++I) Nested = "{\"x\":" + Nested + "}";
            Check(Read(State, Nested, K % 16 != 0) == LUA_OK, "stack growth");
            lua_pop(State, 1);
        }
        luaC_validate(State);
    }
    lua_gc(State, LUA_GCCOLLECT, 0);
    Verify(State, 5, Last);
    lua_close(State);
    std::puts("[Discord:Decoder] 1024 retained documents, 1024 duplicate errors, 128 deep reads under hard stack and full GC validation passed");
}
