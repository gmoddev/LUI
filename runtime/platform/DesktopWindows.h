#pragma once

#include "LuiRuntime.h"
#include "LuiExtension.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace Lui::Desktop {

// The host owns this object and calls Pump on the runtime owner thread.
// Native handles and identity checks stay inside the provider.
class DesktopWindows {
public:
    using Json = nlohmann::json;
    using Key = uintptr_t;
    struct Record {
        std::string Identity, Title, Application, Class;
        bool Active = false, Minimized = false, CanActivate = false;
        bool CanMinimize = false, CanRestore = false;
        bool WasActive = false, Maximized = false, CanMaximize = false;
        bool CanClose = false, CanArrange = false, CanMoveDisplay = false;
        uint32_t Display = 0; // live ordinal, available only with DesktopWindowLayout
        bool operator==(const Record& Other) const {
            return Identity == Other.Identity && Title == Other.Title && Application == Other.Application
                && Class == Other.Class && Active == Other.Active && Minimized == Other.Minimized
                && CanActivate == Other.CanActivate && CanMinimize == Other.CanMinimize
                && CanRestore == Other.CanRestore && WasActive == Other.WasActive
                && Maximized == Other.Maximized && CanMaximize == Other.CanMaximize
                && CanClose == Other.CanClose && CanArrange == Other.CanArrange
                && CanMoveDisplay == Other.CanMoveDisplay && Display == Other.Display;
        }
    };

    explicit DesktopWindows(LuiRuntime* Runtime, bool Granted)
        : Status(Granted ? "Unsupported" : "Denied"), Runtime(Runtime) {}
    virtual ~DesktopWindows() = default;

    bool Register() {
        return Lui_RegisterHostMethod(Runtime, "DesktopWindows", "Read",
            "(Self: DesktopWindows, After: number) -> string", Read, this)
            && Lui_RegisterHostMethod(Runtime, "DesktopWindows", "Request",
            "(Self: DesktopWindows, Id: string, Action: string) -> string", Request, this)
            && Lui_RegisterHostMethod(Runtime, "DesktopWindows", "Icon",
            "(Self: DesktopWindows, Id: string) -> string", Icon, this)
            && Lui_RegisterHostSignal(Runtime, "DesktopWindows", "Changed", "Signal<number>");
    }

    // Separate opt-in contract. Existing DesktopWindows projects retain their
    // exact registration digest and the original 16-pixel Icon result.
    bool RegisterIcons() {
        return Lui_RegisterHostMethod(Runtime, "DesktopWindowIcons", "Read",
            "(Self: DesktopWindowIcons, Id: string, Pixels: number) -> string", SizedIcon, this);
    }

    bool RegisterLayout() {
        LayoutEnabled = Lui_RegisterHostMethod(Runtime, "DesktopWindowLayout", "Move",
            "(Self: DesktopWindowLayout, Id: string, Display: number) -> string", Move, this)
            && Lui_RegisterHostMethod(Runtime, "DesktopWindowLayout", "Tile",
            "(Self: DesktopWindowLayout, Id: string, Display: number, Left: number, Top: number, Right: number, Bottom: number) -> string",
            Tile, this);
        return LayoutEnabled;
    }

    void Pump() {
        try { Refresh(); }
        catch (...) { return; }
        if (Published == Revision) return;
        const auto Pending = Revision;
        LuiValueV1 Argument{sizeof(LuiValueV1), LUI_VALUE_NUMBER, static_cast<double>(Pending)};
        if (Lui_EmitHostSignal(Runtime, "DesktopWindows", "Changed", &Argument, 1))
            Published = Pending;
    }

protected:
    static constexpr size_t MaxWindows = 256;
    static constexpr size_t MaxDirty = 512;
    static constexpr size_t MaxText = 128;
    std::string Status;

    struct Region { double Left, Top, Right, Bottom; };
    bool LayoutEnabled = false;
    virtual const char* Place(Key, const Record&, uint32_t, const Region*) { return "Unsupported"; }
    virtual void Refresh() {}
    virtual const char* Perform(Key, const Record&, std::string_view) { return "Unsupported"; }
    virtual std::string ReadIcon(Key, const Record&, int) { return {}; }
    bool Tracks(Key Native) const { return Entries.count(Native) != 0; }
    const Record* Tracked(Key Native) const {
        const auto At = Entries.find(Native);
        return At == Entries.end() ? nullptr : &At->second.Data;
    }
    std::string_view WindowId(Key Native) const {
        const auto At = Entries.find(Native);
        if (At == Entries.end()) return {};
        return At->second.Id;
    }
    Key WindowKey(std::string_view Id) const {
        for (const auto& [Native, Item] : Entries) if (Item.Id == Id) return Native;
        return 0;
    }

    // A native destroy event forces retirement even if the same key appears in
    // the next inventory. Overflow forces retirement of every uncertain key.
    void Commit(std::string NextStatus, std::map<Key, Record> Next,
        const std::set<Key>& Retired = {}, bool Reset = false) {
        Json Removed = Json::array(), Upsert = Json::array();
        for (auto It = Entries.begin(); It != Entries.end();) {
            const auto Found = Next.find(It->first);
            if (Reset || Retired.count(It->first) || Found == Next.end()
                || Found->second.Identity != It->second.Data.Identity) {
                Removed.push_back(It->second.Id);
                It = Entries.erase(It);
            } else ++It;
        }
        for (auto& [Native, Data] : Next) {
            auto At = Entries.find(Native);
            if (At == Entries.end()) {
                At = Entries.emplace(Native, Entry{std::to_string(++LastId), std::move(Data)}).first;
            } else {
                if (At->second.Data == Data) continue;
                At->second.Data = std::move(Data);
            }
            Upsert.push_back(Serialize(At->second));
        }
        if (NextStatus == Status && Removed.empty() && Upsert.empty()) return;
        Status = std::move(NextStatus);
        Delta = {{"After", Revision}, {"Revision", Revision + 1}, {"Status", Status},
            {"Removed", std::move(Removed)}, {"Upsert", std::move(Upsert)}, {"Reset", false}};
        ++Revision;
    }

private:
    struct Entry { std::string Id; Record Data; };
    LuiRuntime* Runtime;
    std::map<Key, Entry> Entries;
    uint64_t Revision = 1, Published = 1, LastId = 0;
    Json Delta;
    std::string Reply;

    static Json Serialize(const Entry& Window) {
        const auto& Data = Window.Data;
        Json Value = {{"Id", Window.Id}, {"Active", Data.Active}, {"Minimized", Data.Minimized},
            {"CanActivate", Data.CanActivate}, {"CanMinimize", Data.CanMinimize},
            {"CanRestore", Data.CanRestore}, {"WasActive", Data.WasActive}, {"Maximized", Data.Maximized},
            {"CanMaximize", Data.CanMaximize}, {"CanClose", Data.CanClose},
            {"CanArrange", Data.CanArrange}, {"CanMoveDisplay", Data.CanMoveDisplay}};
        if (Data.Display) Value["Display"] = Data.Display;
        if (!Data.Title.empty()) Value["Title"] = Data.Title;
        if (!Data.Application.empty()) Value["Application"] = Data.Application;
        if (!Data.Class.empty()) Value["Class"] = Data.Class;
        return Value;
    }

    int Return(LuiValueV1* Out, std::string Value) {
        Reply = std::move(Value);
        *Out = {sizeof(LuiValueV1), LUI_VALUE_STRING, 0, Reply.data(), Reply.size(), 0, 0};
        return 1;
    }

    static int LUI_EXTENSION_CALL Read(void* Context, const LuiValueV1* Args, uint32_t Count, LuiValueV1* Out) {
        auto& Self = *static_cast<DesktopWindows*>(Context);
        try {
            if (Count != 1 || Args[0].Type != LUI_VALUE_NUMBER) return 0;
            Self.Refresh();
            const auto Current = static_cast<double>(Self.Revision);
            Json Value;
            if (Args[0].Number == Current) {
                Value = {{"After", Self.Revision}, {"Revision", Self.Revision}, {"Status", Self.Status},
                    {"Reset", false}, {"Upsert", Json::array()}, {"Removed", Json::array()}};
            } else if (Self.Revision > 1 && Args[0].Number == Current - 1) {
                Value = Self.Delta;
            } else {
                Json Windows = Json::array();
                for (const auto& [Native, Item] : Self.Entries) Windows.push_back(Serialize(Item));
                Value = {{"Revision", Self.Revision}, {"Status", Self.Status}, {"Reset", true},
                    {"Upsert", std::move(Windows)}, {"Removed", Json::array()}};
            }
            return Self.Return(Out, Value.dump(-1, ' ', false, Json::error_handler_t::replace));
        } catch (...) { return 0; }
    }

    static int LUI_EXTENSION_CALL Request(void* Context, const LuiValueV1* Args, uint32_t Count, LuiValueV1* Out) {
        auto& Self = *static_cast<DesktopWindows*>(Context);
        try {
            if (Count != 2 || Args[0].Type != LUI_VALUE_STRING || Args[1].Type != LUI_VALUE_STRING
                || !Args[0].Text || !Args[1].Text || Args[0].TextLength > 24 || Args[1].TextLength > 16)
                return Self.Return(Out, "InvalidRequest");
            std::string_view Id(Args[0].Text, Args[0].TextLength), Action(Args[1].Text, Args[1].TextLength);
            if (Action != "Activate" && Action != "Minimize" && Action != "Restore"
                && Action != "Maximize" && Action != "RestoreDown" && Action != "Close"
                && Action != "TileLeft" && Action != "TileRight" && Action != "NextDisplay")
                return Self.Return(Out, "Unsupported");
            Self.Refresh();
            if (Self.Status != "Available" && Self.Status != "Partial")
                return Self.Return(Out, Self.Status);
            for (const auto& [Native, Item] : Self.Entries) {
                if (Item.Id != Id) continue;
                const auto& Data = Item.Data;
                if ((Action == "Close" && !Data.CanClose)
                    || (Action == "Maximize" && !Data.CanMaximize)
                    || (Action == "RestoreDown" && !Data.Maximized)
                    || ((Action == "TileLeft" || Action == "TileRight") && !Data.CanArrange)
                    || (Action == "NextDisplay" && !Data.CanMoveDisplay))
                    return Self.Return(Out, "Unsupported");
                return Self.Return(Out, Self.Perform(Native, Data, Action));
            }
            return Self.Return(Out, "Closed");
        } catch (...) { return Self.Return(Out, "Unconfirmed"); }
    }

    // Coordinates describe two edges on each axis of the work area. Shared
    // edges are rounded by the platform once, avoiding gaps at fractional DPI.
    int Placement(const LuiValueV1* Args, uint32_t Count, LuiValueV1* Out, bool Resize) {
        try {
            if (Count != (Resize ? 6u : 2u) || Args[0].Type != LUI_VALUE_STRING || !Args[0].Text
                || !Args[0].TextLength || Args[0].TextLength > 24) return Return(Out, "InvalidRequest");
            for (uint32_t I = 1; I < Count; ++I) {
                if (Args[I].Type != LUI_VALUE_NUMBER || !std::isfinite(Args[I].Number))
                    return Return(Out, "InvalidRequest");
            }
            double Target = Args[1].Number;
            if (Target < 1 || Target > 256 || Target != std::floor(Target)) return Return(Out, "InvalidRequest");
            Region Area{};
            if (Resize) {
                Area = {Args[2].Number, Args[3].Number, Args[4].Number, Args[5].Number};
                if (Area.Left < 0 || Area.Top < 0 || Area.Right > 1 || Area.Bottom > 1 ||
                    Area.Left >= Area.Right || Area.Top >= Area.Bottom) return Return(Out, "InvalidRequest");
            }
            std::string_view Id(Args[0].Text, Args[0].TextLength);
            Refresh();
            if (Status != "Available" && Status != "Partial") return Return(Out, Status);
            auto Handle = WindowKey(Id);
            auto Data = Tracked(Handle);
            if (!Handle || !Data) return Return(Out, "Closed");
            if (!Data->Display || Data->Minimized || (Resize && !Data->CanArrange) ||
                (Target != Data->Display && !Data->CanMoveDisplay)) return Return(Out, "Unsupported");
            return Return(Out, Place(Handle, *Data, static_cast<uint32_t>(Target), Resize ? &Area : nullptr));
        } catch (...) { return Return(Out, "Unconfirmed"); }
    }

    static int LUI_EXTENSION_CALL Move(void* Context, const LuiValueV1* Args, uint32_t Count, LuiValueV1* Out) {
        return static_cast<DesktopWindows*>(Context)->Placement(Args, Count, Out, false);
    }

    static int LUI_EXTENSION_CALL Tile(void* Context, const LuiValueV1* Args, uint32_t Count, LuiValueV1* Out) {
        return static_cast<DesktopWindows*>(Context)->Placement(Args, Count, Out, true);
    }

    static int LUI_EXTENSION_CALL Icon(void* Context, const LuiValueV1* Args, uint32_t Count, LuiValueV1* Out) {
        auto& Self = *static_cast<DesktopWindows*>(Context);
        return Self.GetIcon(Args, Count, Out, 16);
    }

    static int LUI_EXTENSION_CALL SizedIcon(void* Context, const LuiValueV1* Args, uint32_t Count, LuiValueV1* Out) {
        auto& Self = *static_cast<DesktopWindows*>(Context);
        if (Count != 2 || Args[1].Type != LUI_VALUE_NUMBER ||
            (Args[1].Number != 16 && Args[1].Number != 32 && Args[1].Number != 48))
            return Self.Return(Out, {});
        return Self.GetIcon(Args, 1, Out, static_cast<int>(Args[1].Number));
    }

    int GetIcon(const LuiValueV1* Args, uint32_t Count, LuiValueV1* Out, int Edge) {
        try {
            if (Count != 1 || Args[0].Type != LUI_VALUE_STRING || !Args[0].Text || Args[0].TextLength > 24)
                return Return(Out, {});
            const std::string_view Id(Args[0].Text, Args[0].TextLength);
            Refresh();
            for (const auto& [Native, Item] : Entries)
                if (Item.Id == Id) return Return(Out, ReadIcon(Native, Item.Data, Edge));
        } catch (...) {}
        return Return(Out, {});
    }
};

}
