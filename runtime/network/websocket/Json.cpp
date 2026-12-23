// A synchronous JSON reader for text protocols. Produce the caller's Luau
// values directly, with no second document tree or retained packet cache.
#include "../../internal/Network.h"
#include "Protocol.h"
#include "lua.h"
#include "lualib.h"
#include "lstate.h"
#include "ltable.h"
#include "lgc.h"
#include "lstring.h"
#include "ldo.h"

#include <cmath>
#include <cstring>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#endif

namespace {
// This translation unit uses the pinned Luau VM's private table and GC
// operations. Keep the VM stack roots and barriers paired when updating Luau.
constexpr int MaxDepth = 64;
constexpr int MaxNodes = 100000;
constexpr size_t MaxBytes = 1024 * 1024;
// Fixed cost per decoder. Both are VM allocations charged to the caller.
constexpr size_t HintCount = 64;
constexpr size_t KeyCount = 128;
constexpr size_t MaxKeyLength = 24;

enum Capture { Null, ArrayMarker, ObjectMarker, FieldCounts, FieldNames, CaptureCount };

[[noreturn]] void Reject(lua_State* State, const char* Error = "[LUI:Json] InvalidJson") {
    lua_pushstring(State, Error);
    lua_error(State);
}

struct Reader {
    lua_State* State;
    const char* Next;
    const char* End;
    unsigned char* Sizes;
    LuaTable* Keys;
    const TValue* Captured;
    int Nodes = 0;

    void Charge() {
        if (++Nodes > MaxNodes) Reject(State, "[LUI:Json] LimitExceeded");
        if ((Nodes & 63) == 0) {
            if (auto Interrupt = lua_callbacks(State)->interrupt) Interrupt(State, -1);
        }
    }

    char Peek() const { return Next == End ? 0 : *Next; }
    bool Take(char Expected) {
        if (Next == End || *Next != Expected) return false;
        ++Next;
        return true;
    }
    char Space() {
        while (Next < End) {
            const char Byte = *Next;
            if (static_cast<unsigned char>(Byte) > 32) return Byte;
            if (Byte != ' ' && Byte != '\n' && Byte != '\r' && Byte != '\t') return Byte;
            ++Next;
        }
        return 0;
    }

    unsigned Hex() {
        if (End - Next < 4) Reject(State);
        unsigned Value = 0;
        for (int Index = 0; Index < 4; ++Index) {
            const char Byte = *Next++;
            Value *= 16;
            if (Byte >= '0' && Byte <= '9') Value += Byte - '0';
            else if (Byte >= 'a' && Byte <= 'f') Value += Byte - 'a' + 10;
            else if (Byte >= 'A' && Byte <= 'F') Value += Byte - 'A' + 10;
            else Reject(State);
        }
        return Value;
    }

    void Unicode(luaL_Strbuf& Text) {
        unsigned Value = Hex();
        if (Value >= 0xd800 && Value < 0xdc00) {
            if (!Take('\\') || !Take('u')) Reject(State);
            const unsigned Low = Hex();
            if (Low < 0xdc00 || Low > 0xdfff) Reject(State);
            Value = 0x10000 + (Value - 0xd800) * 1024 + (Low - 0xdc00);
        } else if (Value >= 0xdc00 && Value <= 0xdfff) Reject(State);
        if (Value < 0x80) {
            luaL_addchar(&Text, Value);
            return;
        }
        if (Value < 0x800) {
            luaL_addchar(&Text, 0xc0 | (Value >> 6));
        } else {
            if (Value < 0x10000) {
                luaL_addchar(&Text, 0xe0 | (Value >> 12));
            } else {
                luaL_addchar(&Text, 0xf0 | (Value >> 18));
                luaL_addchar(&Text, 0x80 | ((Value >> 12) & 63));
            }
            luaL_addchar(&Text, 0x80 | ((Value >> 6) & 63));
        }
        luaL_addchar(&Text, 0x80 | (Value & 63));
    }

    void Scan() {
#if defined(_M_X64) || defined(__SSE2__)
        // Skip entire runs of unescaped text. UTF-8 has already been checked.
        while (End - Next >= 16) {
            const auto Block = _mm_loadu_si128(reinterpret_cast<const __m128i*>(Next));
            const auto Quotes = _mm_cmpeq_epi8(Block, _mm_set1_epi8('"'));
            const auto Escapes = _mm_cmpeq_epi8(Block, _mm_set1_epi8('\\'));
            const auto Limit = _mm_set1_epi8(31);
            const auto Controls = _mm_cmpeq_epi8(_mm_max_epu8(Block, Limit), Limit);
            const unsigned Mask = _mm_movemask_epi8(_mm_or_si128(Controls, _mm_or_si128(Quotes, Escapes)));
            if (Mask) {
#if defined(_MSC_VER)
                unsigned long First;
                _BitScanForward(&First, Mask);
                Next += First;
#else
                Next += __builtin_ctz(Mask);
#endif
                return;
            }
            Next += 16;
        }
#endif
        while (Next < End && *Next != '"' && *Next != '\\' && static_cast<unsigned char>(*Next) >= 32) ++Next;
    }

    // Allocate scratch space only on escape and charge it to the VM.
    void Escaped(const char* Start) {
        luaL_Strbuf Text;
        luaL_buffinit(State, &Text);
        for (;;) {
            luaL_addlstring(&Text, Start, Next - Start);
            if (Take('"')) {
                luaL_pushresult(&Text);
                return;
            }
            if (!Take('\\') || Next == End) Reject(State);
            const char Escape = *Next++;
            switch (Escape) {
            case '"': case '\\': case '/': luaL_addchar(&Text, Escape); break;
            case 'n': luaL_addchar(&Text, '\n'); break;
            case 'r': luaL_addchar(&Text, '\r'); break;
            case 't': luaL_addchar(&Text, '\t'); break;
            case 'b': luaL_addchar(&Text, '\b'); break;
            case 'f': luaL_addchar(&Text, '\f'); break;
            case 'u': Unicode(Text); break;
            default: Reject(State);
            }
            Start = Next;
            Scan();
        }
    }

    // Interned field names recur often on a single connection. The private
    // array holds only short keys, never parsed values. A cache hit is exact,
    // even for embedded NULs. Escaped keys use the ordinary string decoder.
    template<bool IsKey = false>
    void String() {
        const char* Start = ++Next;
        Scan();
        if (!Take('"')) {
            Escaped(Start);
            return;
        }
        const size_t Length = Next - 1 - Start;
        TValue* Entry = nullptr;
        if (IsKey && Length && Length <= MaxKeyLength) {
            const auto* Bytes = reinterpret_cast<const unsigned char*>(Start);
            const size_t Index = (Length * 57 + Bytes[0] * 7 + Bytes[Length / 2] * 13 + Bytes[Length - 1]) % KeyCount;
            Entry = &Keys->array[Index];
            if (ttisstring(Entry)) {
                const auto* Known = tsvalue(Entry);
                if (Known->len == Length && !std::memcmp(getstr(Known), Start, Length)) {
                    luaC_threadbarrier(State);
                    setobj2s(State, State->top, Entry);
                    ++State->top;
                    return;
                }
            }
        }
        // DecodeDocument already reserved the stack for the full recursion.
        luaC_checkGC(State);
        luaC_threadbarrier(State);
        setsvalue(State, State->top, luaS_newlstr(State, Start, Length));
        ++State->top;
        if (Entry) {
            setobj2t(State, Entry, State->top - 1);
            luaC_barriert(State, Keys, Entry);
        }
    }

    static bool Digit(char Value) { return Value >= '0' && Value <= '9'; }

    void Digits() {
        if (!Digit(Peek())) Reject(State);
        do { ++Next; } while (Digit(Peek()));
    }

    void Number() {
        const char* Start = Next;
        const bool Negative = Take('-');
        const char* First = Next;
        uint64_t Integer = 0;
        if (!Take('0')) {
            if (!Digit(Peek())) Reject(State);
            // Unsigned wrap on a long token is harmless. Only the first
            // fifteen digits can take the exact path below.
            do { Integer = Integer * 10 + (*Next++ - '0'); } while (Digit(Peek()));
        }
        if (Peek() != '.' && Peek() != 'e' && Peek() != 'E' && Next - First <= 15) {
            const double Exact = static_cast<double>(Integer);
            setnvalue(State->top, Negative ? -Exact : Exact);
            ++State->top;
            return;
        }
        if (Take('.')) Digits();
        if (Take('e') || Take('E')) {
            if (!Take('+')) Take('-');
            Digits();
        }
        // Use the same conversion as Luau tonumber for fractional and long
        // literals, after checking the narrower JSON grammar.
        lua_pushlstring(State, Start, Next - Start);
        int Valid = 0;
        const double Value = lua_tonumberx(State, -1, &Valid);
        if (!Valid || !std::isfinite(Value)) Reject(State);
        lua_pop(State, 1);
        lua_pushnumber(State, Value);
    }

    void Literal(const char* Expected, size_t Length) {
        if (size_t(End - Next) < Length || std::memcmp(Next, Expected, Length) != 0) Reject(State);
        Next += Length;
    }

    void Container(int Items, int Fields, Capture Marker) {
        luaC_checkGC(State);
        luaC_threadbarrier(State);
        LuaTable* Table = luaH_new(State, Items, Fields);
        // Both the new table and the marker are live and the new table is
        // white. The decoder accepts only frozen empty marker tables.
        Table->metatable = hvalue(&Captured[Marker]);
        sethvalue(State, State->top, Table);
        ++State->top;
    }

    void Array(int Depth) {
        ++Next;
        Container(Space() == ']' ? 0 : 1, 0, ArrayMarker);
        if (!Take(']')) {
            int Index = 0;
            do {
                Value(Depth + 1);
                lua_rawseti(State, -2, ++Index);
                if (Peek() != ',') Space();
            } while (Take(','));
            if (!Take(']')) Reject(State);
        }
    }

    void Object(int Depth) {
        ++Next;
        const bool Empty = Space() == '}';
        // Estimate shape by depth and first key byte. Store only counts, never
        // keys or values. A collision can only affect initial table capacity.
        const unsigned First = End - Next > 1 ? static_cast<unsigned char>(Next[1]) : 0;
        auto& Hint = Sizes[(Depth * 13 + First) % HintCount];
        Container(0, Empty ? 0 : Hint, ObjectMarker);
        if (!Take('}')) {
            unsigned Fields = 0;
            do {
                Charge();
                if (Peek() != '"' && Space() != '"') Reject(State);
                String<true>();
                // The pinned VM's string setter both looks up and, if needed,
                // inserts the key. JSON null has a non-nil marker, so only a
                // new field can have a nil slot. Reserve it before parsing its
                // value to preserve duplicate-key error precedence.
                LuaTable* Table = hvalue(State->top - 2);
                TValue* Slot = luaH_setstr(State, Table, tsvalue(State->top - 1));
                if (!ttisnil(Slot)) Reject(State, "[LUI:Json] DuplicateKey");
                setbvalue(Slot, 0);
                --State->top;
                ++Fields;
                if (!Take(':')) {
                    if (Space() != ':') Reject(State);
                    ++Next;
                }
                Value(Depth + 1);
                // No stack pointer survives recursion. The fresh, strong
                // table stays rooted, and no nested parser can resize it.
                setobj2t(State, Slot, State->top - 1);
                luaC_barriert(State, Table, State->top - 1);
                --State->top;
                if (Peek() != ',') Space();
            } while (Take(','));
            if (!Take('}')) Reject(State);
            Hint = static_cast<unsigned char>(Fields > 32 ? 32 : Fields);
        }
    }

    void Value(int Depth) {
        Charge();
        if (Depth > MaxDepth) Reject(State, "[LUI:Json] LimitExceeded");
        switch (Space()) {
        case '"': String(); break;
        case '{': Object(Depth); break;
        case '[': Array(Depth); break;
        case 't': Literal("true", 4); lua_pushboolean(State, true); break;
        case 'f': Literal("false", 5); lua_pushboolean(State, false); break;
        case 'n':
            Literal("null", 4);
            luaC_threadbarrier(State);
            setobj2s(State, State->top, &Captured[Null]);
            ++State->top;
            break;
        default: Number(); break;
        }
    }
};

int DecodeDocument(lua_State* State, Closure* Decoder, const char* Data, size_t Length, bool Validated) {
    if (Length > MaxBytes) Reject(State, "[LUI:Json] LimitExceeded");
    if (!Validated && !Lui::WebSocket::ValidUtf8(std::string_view(Data, Length))) Reject(State, "[LUI:Json] InvalidUtf8");
    // Reserve stack space for ancestors, keys and API temporaries. No recursive
    // VM calls, no C++ document allocations and no borrowed memory on return.
    if (!lua_checkstack(State, 2 * MaxDepth + 8)) Reject(State, "[LUI:Json] LimitExceeded");
    auto* Captured = Decoder->c.upvals;
    auto* Sizes = reinterpret_cast<unsigned char*>(bufvalue(&Captured[FieldCounts])->data);
    Reader Input{State, Data, Data + Length, Sizes, hvalue(&Captured[FieldNames]), Captured};
    Input.Value(1);
    Input.Space();
    if (Input.Next != Input.End) Reject(State);
    return 1;
}

int Decode(lua_State* State) {
    if (lua_type(State, 1) != LUA_TSTRING) Reject(State, "[LUI:Json] InvalidValue");
    if (lua_gettop(State) != 1) Reject(State, "[LUI:Json] InvalidOptions");
    size_t Length = 0;
    const char* Data = lua_tolstring(State, 1, &Length);
    return DecodeDocument(State, clvalue(State->ci->func), Data, Length, false);
}
} // namespace

bool IsWebSocketJsonDecoder(lua_State* State, int Index) {
    return lua_iscfunction(State, Index) && lua_tocfunction(State, Index) == Decode;
}

int DecodeWebSocketMessage(lua_State* State, const char* Data, size_t Length, bool Binary) {
    // The RFC 6455 parser has already validated the complete text frame,
    // including fragmented input. A binary message has no such guarantee.
    if (Binary) Reject(State, "[LUI:WebSocket] BinaryMessage");
    if (!IsWebSocketJsonDecoder(State, -1)) Reject(State, "[LUI:WebSocket] InvalidDecoder");
    return DecodeDocument(State, clvalue(State->top - 1), Data, Length, !Binary);
}

int GetWebSocketJsonDecoder(lua_State* State) {
    if (lua_gettop(State) != 4) Reject(State, "[LUI:Json] InvalidOptions");
    // Only inert, distinct, immutable markers may be captured. This preserves
    // Null identity and [] versus {} without introducing a second codec model.
    for (int Index = 2; Index <= 4; ++Index) {
        if (lua_type(State, Index) != LUA_TTABLE || !lua_getreadonly(State, Index) || lua_getmetatable(State, Index))
            Reject(State, "[LUI:Json] InvalidOptions");
        lua_pushnil(State);
        if (lua_next(State, Index)) Reject(State, "[LUI:Json] InvalidOptions");
        for (int Prior = 2; Prior < Index; ++Prior)
            if (lua_rawequal(State, Index, Prior)) Reject(State, "[LUI:Json] InvalidOptions");
    }
    std::memset(lua_newbuffer(State, HintCount), 4, HintCount);
    lua_createtable(State, KeyCount, 0);
    lua_pushcclosure(State, Decode, "WebSocketService.DecodeJson", CaptureCount);
    return 1;
}
