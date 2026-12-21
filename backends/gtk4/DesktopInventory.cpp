#include "DesktopInventory.h"
#include <gtk/gtk.h>

#if defined(LUI_GTK_XCB) && defined(GDK_WINDOWING_X11)
#include <gdk/x11/gdkx.h>
#include <xcb/xcb.h>
#include <array>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

struct Free { void operator()(void* Ptr) const { std::free(Ptr); } };
template<typename T> using XcbReply = std::unique_ptr<T, Free>;

class X11Inventory final : public Lui::Desktop::DesktopWindows {
public:
    X11Inventory(LuiRuntime* Runtime, const char* Display) : DesktopWindows(Runtime, true) {
        int Screen = 0;
        Connection = xcb_connect(Display, &Screen);
        if (!Connection || xcb_connection_has_error(Connection)) return;
        auto It = xcb_setup_roots_iterator(xcb_get_setup(Connection));
        for (; Screen > 0 && It.rem; --Screen) xcb_screen_next(&It);
        if (!It.rem) return;
        Root = It.data->root;
        constexpr std::array Names{"_NET_SUPPORTED", "_NET_CLIENT_LIST", "_NET_ACTIVE_WINDOW",
            "_NET_WM_NAME", "UTF8_STRING", "WM_STATE", "WM_CHANGE_STATE", "_NET_WM_STATE",
            "_NET_WM_STATE_SKIP_TASKBAR", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DOCK",
            "_NET_WM_WINDOW_TYPE_DESKTOP", "_NET_WM_ALLOWED_ACTIONS", "_NET_WM_ACTION_MINIMIZE", "_NET_WM_ICON"};
        std::array<xcb_intern_atom_cookie_t, Names.size()> Queries{};
        for (size_t I = 0; I < Names.size(); ++I)
            Queries[I] = xcb_intern_atom(Connection, 0, static_cast<uint16_t>(std::strlen(Names[I])), Names[I]);
        for (size_t I = 0; I < Names.size(); ++I) {
            XcbReply<xcb_intern_atom_reply_t> Atom(xcb_intern_atom_reply(Connection, Queries[I], nullptr));
            if (Atom) Atoms[I] = Atom->atom;
        }
        const uint32_t Mask = XCB_EVENT_MASK_PROPERTY_CHANGE;
        xcb_change_window_attributes(Connection, Root, XCB_CW_EVENT_MASK, &Mask);
        xcb_flush(Connection);
    }

    ~X11Inventory() override { if (Connection) xcb_disconnect(Connection); }

private:
    enum AtomIndex {
        Supported, Clients, Active, Title, Utf8, State, ChangeState, NetState, SkipTaskbar,
        Type, Dock, Desktop, Allowed, CanMinimize, Icon
    };
    xcb_connection_t* Connection = nullptr;
    xcb_window_t Root = XCB_NONE;
    std::array<xcb_atom_t, Icon + 1> Atoms{};
    std::set<xcb_window_t> Watching;
    std::set<Key> Retired;
    bool Dirty = true, Overflow = false;

    XcbReply<xcb_get_property_reply_t> Property(xcb_window_t Window, xcb_atom_t Name, xcb_atom_t Kind,
        uint32_t Length) const {
        return XcbReply<xcb_get_property_reply_t>(xcb_get_property_reply(Connection,
            xcb_get_property(Connection, 0, Window, Name, Kind, 0, Length), nullptr));
    }

    static std::vector<uint32_t> Words(const XcbReply<xcb_get_property_reply_t>& Value) {
        if (!Value || Value->format != 32 || !Value->value_len) return {};
        auto* Data = static_cast<const uint32_t*>(xcb_get_property_value(Value.get()));
        return {Data, Data + Value->value_len};
    }

    static bool Has(const std::vector<uint32_t>& Values, uint32_t Value) {
        return Value != XCB_NONE && std::find(Values.begin(), Values.end(), Value) != Values.end();
    }

    static std::string Text(const XcbReply<xcb_get_property_reply_t>& Value) {
        if (!Value || Value->format != 8 || !Value->value_len) return {};
        return {static_cast<const char*>(xcb_get_property_value(Value.get())), Value->value_len};
    }

    static std::set<xcb_window_t> OwnedWindows() {
        std::set<xcb_window_t> Result;
        auto* Windows = gtk_window_get_toplevels();
        const auto Count = g_list_model_get_n_items(Windows);
        for (guint I = 0; I < Count; ++I) {
            auto* Window = g_list_model_get_item(Windows, I);
            if (!Window) continue;
            auto* Surface = gtk_native_get_surface(GTK_NATIVE(Window));
            if (Surface && GDK_IS_X11_SURFACE(Surface))
                Result.insert(static_cast<xcb_window_t>(gdk_x11_surface_get_xid(Surface)));
            g_object_unref(Window);
        }
        return Result;
    }

    bool CollectEvents() {
        // Bound the batch. While saturated, invalidate references and defer
        // reconciliation until we can drain through pending lifecycle events.
        for (size_t Count = 0; Count < MaxDirty; ++Count) {
            XcbReply<xcb_generic_event_t> Event(xcb_poll_for_event(Connection));
            if (!Event) return true;
            switch (Event->response_type & 0x7f) {
            case XCB_DESTROY_NOTIFY: {
                auto Window = reinterpret_cast<const xcb_destroy_notify_event_t*>(Event.get())->window;
                if (Watching.erase(Window)) {
                    if (Retired.size() < MaxDirty) Retired.insert(Window);
                    else Overflow = true;
                    Dirty = true;
                }
                break;
            }
            case XCB_PROPERTY_NOTIFY: {
                auto* Change = reinterpret_cast<const xcb_property_notify_event_t*>(Event.get());
                if ((Change->window == Root && (Change->atom == Atoms[Clients] || Change->atom == Atoms[Active]
                    || Change->atom == Atoms[Supported])) || Watching.count(Change->window)) Dirty = true;
                break;
            }
            default: break;
            }
        }
        Overflow = Dirty = true;
        return false;
    }

    void Refresh() override {
        if (!Connection || !Root) return;
        if (!CollectEvents()) { Commit("Unavailable", {}); return; }
        if (xcb_connection_has_error(Connection)) { Commit("Unavailable", {}); return; }
        if (!Dirty) return;
        Dirty = false;
        auto Removed = std::exchange(Retired, {});
        const bool Reset = std::exchange(Overflow, false);
        const auto Features = Words(Property(Root, Atoms[Supported], XCB_ATOM_ATOM, 1024));
        const auto List = Property(Root, Atoms[Clients], XCB_ATOM_WINDOW, MaxWindows);
        if (!Has(Features, Atoms[Clients]) || !List || List->format != 32) { Commit("Unsupported", {}); return; }
        const auto Handles = Words(List);
        const auto Focus = Words(Property(Root, Atoms[Active], XCB_ATOM_WINDOW, 1));
        const auto Owned = OwnedWindows();
        std::map<Key, Record> Next;
        std::set<xcb_window_t> Subscriptions;
        struct WindowQuery {
            xcb_window_t Window;
            xcb_get_property_cookie_t States, Types, State, Title, Class, Actions;
        };
        std::vector<WindowQuery> Queries;
        for (auto Window : Handles) {
            if (!Window || Owned.count(Window)) continue;
            if (!Subscriptions.insert(Window).second) continue;
            if (!Watching.count(Window)) {
                const uint32_t Mask = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
                xcb_change_window_attributes(Connection, Window, XCB_CW_EVENT_MASK, &Mask);
            }
            Queries.push_back({Window,
                xcb_get_property(Connection, 0, Window, Atoms[NetState], XCB_ATOM_ATOM, 0, 128),
                xcb_get_property(Connection, 0, Window, Atoms[Type], XCB_ATOM_ATOM, 0, 16),
                xcb_get_property(Connection, 0, Window, Atoms[State], Atoms[State], 0, 2),
                xcb_get_property(Connection, 0, Window, Atoms[Title], Atoms[Utf8], 0, MaxText / 4),
                xcb_get_property(Connection, 0, Window, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 0, MaxText / 4),
                xcb_get_property(Connection, 0, Window, Atoms[Allowed], XCB_ATOM_ATOM, 0, 128)});
        }
        const auto Receive = [&](xcb_get_property_cookie_t Query) {
            return XcbReply<xcb_get_property_reply_t>(xcb_get_property_reply(Connection, Query, nullptr));
        };
        for (const auto& Query : Queries) {
            const auto States = Words(Receive(Query.States));
            const auto Types = Words(Receive(Query.Types));
            const auto WmState = Words(Receive(Query.State));
            auto TitleValue = Receive(Query.Title);
            auto ClassValue = Receive(Query.Class);
            const auto Actions = Words(Receive(Query.Actions));
            if (WmState.empty() || WmState.front() == 0 || Has(States, Atoms[SkipTaskbar])
                || Has(Types, Atoms[Dock]) || Has(Types, Atoms[Desktop])) continue;
            Record Data;
            Data.Title = Text(TitleValue);
            const auto Class = Text(ClassValue);
            if (const auto Split = Class.find('\0'); Split != std::string::npos)
                Data.Class = Class.substr(Split + 1, Class.find('\0', Split + 1) - Split - 1);
            Data.Application = Data.Class;
            Data.Active = !Focus.empty() && Focus.front() == Query.Window;
            Data.Minimized = WmState.front() == 3;
            Data.CanActivate = Has(Features, Atoms[Active]);
            Data.CanMinimize = Data.Minimized || !Has(Features, Atoms[Allowed]) || Has(Actions, Atoms[CanMinimize]);
            Data.CanRestore = Data.Minimized;
            Next.emplace(Query.Window, std::move(Data));
        }
        for (auto Window : Watching) if (!Subscriptions.count(Window)) {
            const uint32_t Mask = 0;
            xcb_change_window_attributes(Connection, Window, XCB_CW_EVENT_MASK, &Mask);
        }
        Watching = std::move(Subscriptions);
        xcb_flush(Connection);
        if (!CollectEvents()) { Commit("Unavailable", {}); return; }
        for (auto Window : Retired) Next.erase(Window);
        Commit(List->bytes_after ? "Partial" : "Available", std::move(Next), Removed, Reset || Overflow);
    }

    const char* Perform(Key KeyValue, const Record& Data, std::string_view Action) override {
        const auto Window = static_cast<xcb_window_t>(KeyValue);
        // This round trip also lets the client queue earlier destroy events.
        const auto List = Words(Property(Root, Atoms[Clients], XCB_ATOM_WINDOW, MaxWindows));
        if (!CollectEvents() || Overflow || Retired.count(KeyValue) || !Has(List, Window)) return "Closed";
        const auto WmState = Words(Property(Window, Atoms[State], Atoms[State], 2));
        if (!CollectEvents() || Overflow || Retired.count(KeyValue) || WmState.empty() || WmState.front() == 0)
            return "Closed";
        const bool Minimized = WmState.front() == 3;
        if (Action == "Restore") {
            if (!Minimized) return "Unchanged";
            if (XcbReply<xcb_generic_error_t> Error(xcb_request_check(Connection,
                xcb_map_window_checked(Connection, Window))); Error) return "Denied";
            return xcb_connection_has_error(Connection) ? "Unavailable" : "Requested";
        }
        xcb_client_message_event_t Event{};
        Event.response_type = XCB_CLIENT_MESSAGE;
        Event.format = 32;
        Event.window = Window;
        if (Action == "Activate") {
            if (!Data.CanActivate) return "Unsupported";
            if (Minimized) return "RestoreFirst";
            Event.type = Atoms[Active];
            Event.data.data32[0] = 2; // Pager / task switcher.
            Event.data.data32[1] = XCB_CURRENT_TIME;
        } else {
            if (Minimized) return "Unchanged";
            if (!Data.CanMinimize) return "Unsupported";
            Event.type = Atoms[ChangeState];
            Event.data.data32[0] = 3; // ICCCM IconicState.
        }
        const uint32_t Mask = XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY;
        XcbReply<xcb_generic_error_t> Error(xcb_request_check(Connection, xcb_send_event_checked(Connection,
            0, Root, Mask, reinterpret_cast<const char*>(&Event))));
        if (Error) return "Denied";
        return xcb_connection_has_error(Connection) ? "Unavailable" : "Requested";
    }

    std::string ReadIcon(Key KeyValue, const Record&, int Requested) override {
        const auto Window = static_cast<xcb_window_t>(KeyValue);
        const auto Pixels = Words(Property(Window, Atoms[Icon], XCB_ATOM_CARDINAL, 65538));
        if (!CollectEvents() || Overflow || Retired.count(KeyValue)) return {};
        const size_t Edge = static_cast<size_t>(Requested);
        size_t Best = 0, Width = 0, Height = 0, Score = 0;
        for (size_t I = 0; I + 2 <= Pixels.size();) {
            size_t W = Pixels[I++], H = Pixels[I++];
            if (!W || !H || W > (Pixels.size() - I) / H) break;
            const auto Size = (std::max)(W, H);
            const auto Distance = Size >= Edge ? Size - Edge : Edge - Size + Edge;
            if (!Width || Distance < Score) { Best = I; Width = W; Height = H; Score = Distance; }
            I += W * H;
        }
        if (!Width) return {};
        std::string Result(Edge * Edge * 4, '\0');
        for (size_t Y = 0; Y < Edge; ++Y) for (size_t X = 0; X < Edge; ++X) {
            const auto Pixel = Pixels[Best + (Y * Height / Edge) * Width + X * Width / Edge];
            const auto Alpha = Pixel >> 24;
            const auto At = (Y * Edge + X) * 4;
            for (unsigned Channel = 0; Channel < 3; ++Channel)
                Result[At + Channel] = static_cast<char>((((Pixel >> (8 * Channel)) & 255) * Alpha + 127) / 255);
            Result[At + 3] = static_cast<char>(Alpha);
        }
        return Result;
    }
};

}
#endif

namespace Lui::Gtk {
std::unique_ptr<Desktop::DesktopWindows> GetDesktopInventory(LuiRuntime* Runtime, bool Granted) {
#if defined(LUI_GTK_XCB) && defined(GDK_WINDOWING_X11)
    auto* Display = gdk_display_get_default();
    if (Granted && Display && GDK_IS_X11_DISPLAY(Display))
        return std::make_unique<X11Inventory>(Runtime, gdk_display_get_name(Display));
#endif
    return std::make_unique<Desktop::DesktopWindows>(Runtime, Granted);
}
}
