#include "DesktopWindows.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <appmodel.h>
#include <dwmapi.h>
#include <algorithm>
#include <array>
#include <iterator>
#include <vector>

namespace {

using InventoryWake = void (LUI_CALL*)();

class WindowsInventory final : public Lui::Desktop::DesktopWindows {
public:
    WindowsInventory(LuiRuntime* Runtime, bool Granted, InventoryWake Wake)
        : DesktopWindows(Runtime, Granted), Wake(Wake) {
        if (!Granted || Owner) return;
        Owner = this;
        Hooks = {
            SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, Event, 0, 0, WINEVENT_OUTOFCONTEXT),
            SetWinEventHook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, nullptr, Event, 0, 0, WINEVENT_OUTOFCONTEXT),
            Observe(EVENT_OBJECT_CREATE, EVENT_OBJECT_HIDE),
            Observe(EVENT_OBJECT_NAMECHANGE, EVENT_OBJECT_NAMECHANGE),
            Observe(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE),
            Observe(EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED)
        };
        for (auto Hook : Hooks) if (!Hook) { Stop(); return; }
        Dirty = true;
    }

    ~WindowsInventory() override { Stop(); }

    void DisplaysChanged() {
        if (LayoutEnabled && Owner == this) Dirty = true;
    }

    uint32_t CopyId(HWND Window, char* Text, uint32_t Size) const {
        const auto Id = WindowId(reinterpret_cast<Key>(Window));
        if (!Text || Id.empty() || Id.size() > Size || Resolve(Id) != Window) return 0;
        std::copy(Id.begin(), Id.end(), Text);
        return static_cast<uint32_t>(Id.size());
    }

    HWND Resolve(std::string_view Id) const {
        if (Owner != this || Overflow) return nullptr;
        const Key Handle = WindowKey(Id);
        const auto* Previous = Tracked(Handle);
        const auto Window = reinterpret_cast<HWND>(Handle);
        DWORD Pid = 0;
        std::string Class;
        if (!Previous || Retired.count(Handle) || !Eligible(Window)
            || Identity(Window, Pid, Class) != Previous->Identity) return nullptr;
        return Window;
    }

    // Private host bridge for matching a running window with an installed
    // application. Never send process paths, PIDs or HWNDs to the script.
    bool ApplicationIdentity(std::string_view Id, wchar_t* Text, DWORD Size) {
        if (Owner != this || !Text || Size < 2) return false;
        const Key Handle = WindowKey(Id);
        const auto* Previous = Tracked(Handle);
        auto Window = reinterpret_cast<HWND>(Handle);
        DWORD Pid = 0;
        std::string Class;
        if (!Previous || Overflow || Retired.count(Handle) || !Eligible(Window)
            || Identity(Window, Pid, Class) != Previous->Identity) return false;
        const auto Process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, Pid);
        if (!Process) return false;
        UINT32 Capacity = Size;
        const bool HasId = GetApplicationUserModelId(Process, &Capacity, Text) == ERROR_SUCCESS && Text[0];
        DWORD PathLength = Size;
        const bool Matched = HasId || QueryFullProcessImageNameW(Process, 0, Text, &PathLength);
        CloseHandle(Process);
        if (Matched && !HasId && Class == "CabinetWClass") {
            // Many shortcuts use explorer.exe to open a specific folder.
            // Match the registered file browser only for its window class
            // and the verified system executable, never its basename alone.
            wchar_t Directory[MAX_PATH]{};
            const UINT Count = GetWindowsDirectoryW(Directory, MAX_PATH);
            if (Count && Count < MAX_PATH) {
                const auto Explorer = std::wstring(Directory, Count) + L"\\explorer.exe";
                constexpr wchar_t ExplorerId[] = L"Microsoft.Windows.Explorer";
                if (Size >= std::size(ExplorerId) && CompareStringOrdinal(Explorer.c_str(), -1, Text, -1, TRUE) == CSTR_EQUAL)
                    std::copy(std::begin(ExplorerId), std::end(ExplorerId), Text);
            }
        }
        return Matched;
    }

private:
    static thread_local WindowsInventory* Owner;
    InventoryWake Wake;
    std::array<HWINEVENTHOOK, 6> Hooks{};
    static HWINEVENTHOOK Observe(DWORD First, DWORD Last) {
        // Avoid subscribing to the entire accessibility range. In particular,
        // high-frequency value and focus updates have no inventory effect.
        return SetWinEventHook(First, Last, nullptr, Event, 0, 0,
            WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    }
    bool Dirty = false, Overflow = false;
    std::set<Key> Retired;
    HWND LastExternal = nullptr;
    struct Screen { HMONITOR Handle; MONITORINFO Info; };
    std::vector<Screen> Monitors;

    uint32_t DisplayFor(HWND Window) const {
        if (Monitors.empty()) return 0;
        const auto Monitor = MonitorFromWindow(Window, MONITOR_DEFAULTTONEAREST);
        for (size_t I = 0; I < Monitors.size(); ++I)
            if (Monitors[I].Handle == Monitor) return static_cast<uint32_t>(I + 1);
        return 0;
    }

    void Stop() {
        for (auto Hook : Hooks) if (Hook) UnhookWinEvent(Hook);
        Hooks = {};
        if (Owner == this) Owner = nullptr;
    }

    static void CALLBACK Event(HWINEVENTHOOK, DWORD Type, HWND Window, LONG Object, LONG Child,
        DWORD, DWORD) noexcept {
        auto* Self = Owner;
        if (!Self || !Window || Object != OBJID_WINDOW || Child != CHILDID_SELF) return;
        switch (Type) {
        case EVENT_OBJECT_DESTROY:
            if (!Self->Tracks(reinterpret_cast<Key>(Window))) return;
            try {
                if (Self->Retired.size() < MaxDirty) Self->Retired.insert(reinterpret_cast<Key>(Window));
                else Self->Overflow = true;
            } catch (...) { Self->Overflow = true; }
            break;
        case EVENT_OBJECT_CREATE: case EVENT_OBJECT_SHOW: case EVENT_OBJECT_HIDE:
        case EVENT_OBJECT_NAMECHANGE: case EVENT_OBJECT_CLOAKED: case EVENT_OBJECT_UNCLOAKED:
            if (GetAncestor(Window, GA_ROOT) != Window) return;
            if (!Self->Tracks(reinterpret_cast<Key>(Window)) && !Eligible(Window)) return;
            break;
        case EVENT_OBJECT_LOCATIONCHANGE: {
            // Track maximize and restore transitions without enumerating on
            // every pixel of an interactive move.
            const auto* Current = Self->Tracked(reinterpret_cast<Key>(Window));
            if (!Current || (Current->Maximized == (IsZoomed(Window) && !IsIconic(Window))
                && (!Self->LayoutEnabled || Current->Display == Self->DisplayFor(Window)))) return;
            break;
        }
        case EVENT_SYSTEM_FOREGROUND: {
            // Foreground changes can coalesce into a single inventory scan.
            // Retain the last external transition even when a press on the
            // host follows before the dispatcher has processed that scan.
            DWORD Pid = 0;
            GetWindowThreadProcessId(Window, &Pid);
            if (Pid && Pid != GetCurrentProcessId()) Self->LastExternal = Window;
            break;
        }
        case EVENT_SYSTEM_MINIMIZESTART: case EVENT_SYSTEM_MINIMIZEEND:
            break;
        default: return;
        }
        if (!std::exchange(Self->Dirty, true) && Self->Wake) Self->Wake();
    }

    static std::string Utf8(std::wstring_view Text) {
        if (Text.empty()) return {};
        int Size = WideCharToMultiByte(CP_UTF8, 0, Text.data(), static_cast<int>(Text.size()),
            nullptr, 0, nullptr, nullptr);
        std::string Result(Size, '\0');
        if (Size) WideCharToMultiByte(CP_UTF8, 0, Text.data(), static_cast<int>(Text.size()),
            Result.data(), Size, nullptr, nullptr);
        Result.resize((std::min)(Result.size(), MaxText));
        return Result;
    }

    static std::string Identity(HWND Window, DWORD& Pid, std::string& Class) {
        const DWORD Thread = GetWindowThreadProcessId(Window, &Pid);
        wchar_t Name[129]{};
        const int Size = GetClassNameW(Window, Name, static_cast<int>(std::size(Name)));
        if (!Thread || !Size) return {};
        Class = Utf8({Name, static_cast<size_t>(Size)});
        return std::to_string(Pid) + ":" + std::to_string(Thread) + ":" + Class;
    }

    static bool Eligible(HWND Window) {
        if (Window == GetShellWindow() || !IsWindowVisible(Window)) return false;
        const auto Style = GetWindowLongPtrW(Window, GWL_EXSTYLE);
        if (!(Style & WS_EX_APPWINDOW) && ((Style & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE))
            || GetWindow(Window, GW_OWNER))) return false;
        DWORD Cloaked = 0;
        return FAILED(DwmGetWindowAttribute(Window, DWMWA_CLOAKED, &Cloaked, sizeof(Cloaked))) || !Cloaked;
    }

    struct Scan {
        const WindowsInventory* Provider = nullptr;
        bool CanReuse = false;
        std::map<Key, Record> Results;
        std::map<DWORD, std::string> Applications;
        bool Partial = false;
        bool Failed = false;
        HWND Active = GetForegroundWindow();
        HWND Previous = nullptr;
        bool Multiple = GetSystemMetrics(SM_CMONITORS) > 1;
    };

    static bool Closable(HWND Window) {
        return IsWindowEnabled(Window) && !(GetClassLongPtrW(Window, GCL_STYLE) & CS_NOCLOSE);
    }

    static BOOL CALLBACK Visit(HWND Window, LPARAM Context) noexcept {
        auto& State = *reinterpret_cast<Scan*>(Context);
        try {
            if (!Eligible(Window)) return TRUE;
            DWORD Pid = 0;
            Record Data;
            Data.Identity = Identity(Window, Pid, Data.Class);
            if (Data.Identity.empty() || Pid == GetCurrentProcessId() || Data.Class == "Shell_TrayWnd"
                || Data.Class == "Shell_SecondaryTrayWnd" || Data.Class == "WorkerW" || Data.Class == "Progman") return TRUE;
            if (State.Results.size() == MaxWindows) { State.Partial = true; return FALSE; }
            auto [App, Inserted] = State.Applications.try_emplace(Pid);
            if (Inserted) {
                const auto Native = reinterpret_cast<Key>(Window);
                const auto* Previous = State.CanReuse ? State.Provider->Tracked(Native) : nullptr;
                if (Previous && Previous->Identity == Data.Identity && !Previous->Application.empty())
                    App->second = Previous->Application;
                else if (auto Process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, Pid)) {
                    wchar_t Path[1024]{};
                    DWORD Length = static_cast<DWORD>(std::size(Path));
                    const auto Found = QueryFullProcessImageNameW(Process, 0, Path, &Length);
                    CloseHandle(Process);
                    if (Found) {
                        std::wstring_view Name(Path, Length);
                        App->second = Utf8(Name.substr(Name.find_last_of(L"\\/") + 1));
                    }
                }
            }
            wchar_t Title[MaxText + 1]{};
            const int Length = GetWindowTextW(Window, Title, static_cast<int>(std::size(Title)));
            Data.Title = Utf8({Title, static_cast<size_t>(Length)});
            Data.Application = App->second;
            Data.Active = State.Active == Window;
            Data.WasActive = State.Previous == Window;
            Data.Minimized = IsIconic(Window);
            Data.Maximized = IsZoomed(Window) && !Data.Minimized;
            Data.CanActivate = true;
            const auto Style = GetWindowLongPtrW(Window, GWL_STYLE);
            Data.CanMinimize = Data.Minimized || (Style & WS_MINIMIZEBOX);
            Data.CanRestore = Data.Minimized;
            Data.CanMaximize = !Data.Maximized && (Style & WS_MAXIMIZEBOX);
            Data.CanClose = Closable(Window);
            const bool Movable = !Data.Minimized && !(GetWindowLongPtrW(Window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
            Data.CanArrange = Movable && (Style & WS_THICKFRAME);
            Data.CanMoveDisplay = Movable && State.Multiple;
            Data.Display = State.Provider->DisplayFor(Window);
            State.Results.emplace(reinterpret_cast<Key>(Window), std::move(Data));
            return TRUE;
        } catch (...) { State.Failed = true; return FALSE; }
    }

    void Refresh() override {
        if (!Dirty || Owner != this) return;
        Dirty = false;
        auto Removed = std::exchange(Retired, {});
        const bool Reset = std::exchange(Overflow, false);
        Scan State;
        State.Provider = this;
        State.CanReuse = !Reset && Removed.empty();
        if (LayoutEnabled) Enumerate(Monitors);
        // A pointer press can activate the host before its button is invoked.
        // Preserve which external window handed foreground to this process.
        // Clear on retirement, never transfer that fact to a reused HWND.
        if (Reset || Removed.count(reinterpret_cast<Key>(LastExternal))) LastExternal = nullptr;
        DWORD ForegroundPid = 0;
        if (State.Active) GetWindowThreadProcessId(State.Active, &ForegroundPid);
        if (ForegroundPid == GetCurrentProcessId()) State.Previous = LastExternal;
        else if (State.Active) LastExternal = State.Active;
        const auto Complete = EnumWindows(Visit, reinterpret_cast<LPARAM>(&State));
        if (State.Failed || (!Complete && !State.Partial)) {
            LastExternal = nullptr;
            Commit("Unavailable", {});
            return;
        }
        if (!State.Results.count(reinterpret_cast<Key>(LastExternal))) LastExternal = nullptr;
        Commit(State.Partial ? "Partial" : "Available", std::move(State.Results), Removed, Reset);
    }

    static BOOL CALLBACK CollectDisplay(HMONITOR Monitor, HDC, LPRECT, LPARAM Context) noexcept {
        auto& Screens = *reinterpret_cast<std::vector<Screen>*>(Context);
        Screen Value{Monitor, {sizeof(MONITORINFO)}};
        if (!GetMonitorInfoW(Monitor, &Value.Info)) return FALSE;
        try { Screens.push_back(Value); } catch (...) { return FALSE; }
        return TRUE;
    }

    static bool Enumerate(std::vector<Screen>& Screens) {
        Screens.clear();
        if (!EnumDisplayMonitors(nullptr, nullptr, CollectDisplay, reinterpret_cast<LPARAM>(&Screens))) {
            Screens.clear();
            return false;
        }
        // Match DesktopSurface.WorkArea ordinals, including negative origins.
        std::sort(Screens.begin(), Screens.end(), [](const auto& A, const auto& B) {
            const auto First = A.Info.dwFlags & MONITORINFOF_PRIMARY, Second = B.Info.dwFlags & MONITORINFOF_PRIMARY;
            if (First != Second) return First > Second;
            const auto& Left = A.Info.rcMonitor;
            const auto& Right = B.Info.rcMonitor;
            return Left.left != Right.left ? Left.left < Right.left : Left.top < Right.top;
        });
        return !Screens.empty();
    }

    static const char* SetRegion(HWND Window, const MONITORINFO& Current, const MONITORINFO& Target, const Region* Area) {
        if (IsIconic(Window) || (GetWindowLongPtrW(Window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return "Unsupported";
        WINDOWPLACEMENT Position{sizeof(Position)};
        if (!GetWindowPlacement(Window, &Position)) return "Unavailable";
        auto& Rect = Position.rcNormalPosition;
        const LONG W = Target.rcWork.right - Target.rcWork.left, H = Target.rcWork.bottom - Target.rcWork.top;
        if (W < 1 || H < 1) return "Unavailable";
        // WINDOWPLACEMENT uses workspace coordinates for normal top-level
        // windows. Top/left shell insets must not be applied a second time.
        const LONG X = Target.rcMonitor.left, Y = Target.rcMonitor.top;
        if (Area) {
            if (!(GetWindowLongPtrW(Window, GWL_STYLE) & WS_THICKFRAME)) return "Unsupported";
            Rect = {X + std::lround(W * Area->Left), Y + std::lround(H * Area->Top),
                X + std::lround(W * Area->Right), Y + std::lround(H * Area->Bottom)};
            if (Rect.right <= Rect.left || Rect.bottom <= Rect.top) return "InvalidRequest";
            Position.showCmd = SW_SHOWNOACTIVATE;
        } else {
            if (EqualRect(&Current.rcMonitor, &Target.rcMonitor)) return "Unchanged";
            const LONG Width = std::clamp(Rect.right - Rect.left, 1L, W);
            const LONG Height = std::clamp(Rect.bottom - Rect.top, 1L, H);
            const LONG Left = X + std::clamp(Rect.left - Current.rcMonitor.left, 0L, W - Width);
            const LONG Top = Y + std::clamp(Rect.top - Current.rcMonitor.top, 0L, H - Height);
            Rect = {Left, Top, Left + Width, Top + Height};
            Position.showCmd = IsZoomed(Window) ? SW_SHOWMAXIMIZED : SW_SHOWNOACTIVATE;
        }
        Position.flags = WPF_ASYNCWINDOWPLACEMENT;
        return SetWindowPlacement(Window, &Position) ? "Requested" : "Denied";
    }

    const char* Place(Key Handle, const Record& Previous, uint32_t Display, const Region* Area) override {
        std::vector<Screen> Screens;
        if (!Enumerate(Screens) || !Display || Display > Screens.size() || Display > Monitors.size() ||
            Screens[Display - 1].Handle != Monitors[Display - 1].Handle) return "Unavailable";
        auto Window = reinterpret_cast<HWND>(Handle);
        DWORD Pid = 0;
        std::string Class;
        if (Overflow || Retired.count(Handle) || !Eligible(Window)
            || Identity(Window, Pid, Class) != Previous.Identity) return "Closed";
        MONITORINFO Current{sizeof(Current)};
        if (!GetMonitorInfoW(MonitorFromWindow(Window, MONITOR_DEFAULTTONEAREST), &Current)) return "Unavailable";
        return SetRegion(Window, Current, Screens[Display - 1].Info, Area);
    }

    static const char* Arrange(HWND Window, std::string_view Action) {
        MONITORINFO Display{sizeof(Display)};
        if (!GetMonitorInfoW(MonitorFromWindow(Window, MONITOR_DEFAULTTONEAREST), &Display)) return "Unavailable";
        if (Action == "NextDisplay") {
            std::vector<Screen> Screens;
            if (!Enumerate(Screens) || Screens.size() < 2) return "Unsupported";
            // Preserve the original physical left-to-right cycle.
            std::sort(Screens.begin(), Screens.end(), [](const auto& A, const auto& B) {
                return A.Info.rcMonitor.left != B.Info.rcMonitor.left ? A.Info.rcMonitor.left < B.Info.rcMonitor.left
                    : A.Info.rcMonitor.top < B.Info.rcMonitor.top;
            });
            auto Current = std::find_if(Screens.begin(), Screens.end(), [&](const auto& Candidate) {
                return EqualRect(&Candidate.Info.rcMonitor, &Display.rcMonitor);
            });
            if (Current == Screens.end()) return "Unavailable";
            return SetRegion(Window, Display, (++Current == Screens.end() ? Screens.front() : *Current).Info, nullptr);
        }
        const Region Half = Action == "TileLeft" ? Region{0, 0, .5, 1} : Region{.5, 0, 1, 1};
        return SetRegion(Window, Display, Display, &Half);
    }

    const char* Perform(Key Handle, const Record& Previous, std::string_view Action) override {
        auto Window = reinterpret_cast<HWND>(Handle);
        DWORD Pid = 0;
        std::string Class;
        if (Overflow || Retired.count(Handle) || !Eligible(Window)
            || Identity(Window, Pid, Class) != Previous.Identity) return "Closed";
        if (Action == "Activate") {
            if (GetForegroundWindow() == Window) return "Applied";
            if (IsIconic(Window)) return "RestoreFirst";
            return SetForegroundWindow(Window) ? "Requested" : "Denied";
        }
        if (Action == "Close") {
            if (!Closable(Window)) return "Unsupported";
            // Normal cooperative close. Applications own save prompts and vetoes.
            return PostMessageW(Window, WM_CLOSE, 0, 0) ? "Requested" : "Denied";
        }
        if (Action == "Maximize") {
            if (IsZoomed(Window)) return "Unchanged";
            if (!(GetWindowLongPtrW(Window, GWL_STYLE) & WS_MAXIMIZEBOX)) return "Unsupported";
            return ShowWindowAsync(Window, SW_MAXIMIZE) ? "Requested" : "Denied";
        }
        if (Action == "RestoreDown") {
            if (!IsZoomed(Window) || IsIconic(Window)) return "Unchanged";
            return ShowWindowAsync(Window, SW_RESTORE) ? "Requested" : "Denied";
        }
        if (Action == "TileLeft" || Action == "TileRight" || Action == "NextDisplay")
            return Arrange(Window, Action);
        if (Action != "Minimize" && Action != "Restore") return "Unsupported";
        const bool Minimize = Action == "Minimize";
        if (static_cast<bool>(IsIconic(Window)) == Minimize) return "Unchanged";
        if (Minimize && !(GetWindowLongPtrW(Window, GWL_STYLE) & WS_MINIMIZEBOX)) return "Unsupported";
        return ShowWindowAsync(Window, Minimize ? SW_SHOWMINNOACTIVE : SW_RESTORE) ? "Requested" : "Denied";
    }

    std::string ReadIcon(Key Handle, const Record& Previous, int Edge) override {
        auto Window = reinterpret_cast<HWND>(Handle);
        DWORD Pid = 0;
        std::string Class;
        if (Overflow || Retired.count(Handle) || !Eligible(Window)
            || Identity(Window, Pid, Class) != Previous.Identity) return {};
        const bool Small = Edge == 16;
        auto Icon = reinterpret_cast<HICON>(GetClassLongPtrW(Window, Small ? GCLP_HICONSM : GCLP_HICON));
        if (!Icon && Small) Icon = reinterpret_cast<HICON>(GetClassLongPtrW(Window, GCLP_HICON));
        if (!Icon) {
            DWORD_PTR Result = 0;
            if (SendMessageTimeoutW(Window, WM_GETICON, Small ? ICON_SMALL2 : ICON_BIG, Edge == 48 ? 144 : 96,
                SMTO_ABORTIFHUNG | SMTO_BLOCK, 20, &Result))
                Icon = reinterpret_cast<HICON>(Result);
        }
        if (!Icon && !Small) return {}; // The client may still request the smaller resource.
        if (!Icon) Icon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
        if (!Icon) return {};

        const int Bytes = Edge * Edge * 4;
        // Two backgrounds recover opacity for both alpha icons and legacy
        // masked icons without exposing GDI objects to the caller.
        std::string Result(Bytes, '\0');
        std::array<unsigned char, 48 * 48 * 4> Black{};
        BITMAPINFO Info{};
        Info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        Info.bmiHeader.biWidth = Edge;
        Info.bmiHeader.biHeight = -Edge;
        Info.bmiHeader.biPlanes = 1;
        Info.bmiHeader.biBitCount = 32;
        void* Bits = nullptr;
        HDC Dc = CreateCompatibleDC(nullptr);
        if (!Dc) return {};
        HBITMAP Bitmap = CreateDIBSection(Dc, &Info, DIB_RGB_COLORS, &Bits, nullptr, 0);
        auto Old = Bitmap && Bits ? SelectObject(Dc, Bitmap) : nullptr;
        bool Drawn = false;
        if (Old && Old != HGDI_ERROR) {
            auto* Pixels = static_cast<unsigned char*>(Bits);
            std::fill_n(Pixels, Bytes, 0);
            const auto Dark = DrawIconEx(Dc, 0, 0, Icon, Edge, Edge, 0, nullptr, DI_NORMAL);
            GdiFlush();
            std::copy_n(Pixels, Bytes, Black.begin());
            std::fill_n(Pixels, Bytes, 255);
            const auto Light = DrawIconEx(Dc, 0, 0, Icon, Edge, Edge, 0, nullptr, DI_NORMAL);
            GdiFlush();
            Drawn = Dark && Light;
            for (int I = 0; I < Bytes && Drawn; I += 4) {
                int Alpha = 255 - (std::clamp)(int(Pixels[I + 1]) - int(Black[I + 1]), 0, 255);
                for (int Channel = 0; Channel < 3; ++Channel)
                    Result[I + Channel] = static_cast<char>((std::min)(int(Black[I + Channel]), Alpha));
                Result[I + 3] = static_cast<char>(Alpha);
            }
            SelectObject(Dc, Old);
        }
        if (Bitmap) DeleteObject(Bitmap);
        DeleteDC(Dc);
        return Drawn ? Result : std::string{};
    }
};

thread_local WindowsInventory* WindowsInventory::Owner = nullptr;

}

extern "C" LUI_API void* LUI_CALL Lui_StartWindowsInventory(LuiRuntime* Runtime, int Granted, InventoryWake Wake) {
    try {
        auto* Provider = new WindowsInventory(Runtime, Granted != 0, Wake);
        if (Provider->Register()) return Provider;
        // The owner may still have a partially registered callback. Startup
        // aborts before entry and the runtime drops those bindings on teardown.
        delete Provider;
    } catch (...) {}
    return nullptr;
}

extern "C" LUI_API void LUI_CALL Lui_PumpWindowsInventory(void* Provider) {
    try { if (Provider) static_cast<WindowsInventory*>(Provider)->Pump(); }
    catch (...) {}
}

extern "C" LUI_API int LUI_CALL Lui_RegisterWindowsInventoryLayout(void* Provider) {
    try { return Provider && static_cast<WindowsInventory*>(Provider)->RegisterLayout(); }
    catch (...) { return 0; }
}

extern "C" LUI_API void LUI_CALL Lui_WindowsInventoryDisplaysChanged(void* Provider) {
    if (Provider) static_cast<WindowsInventory*>(Provider)->DisplaysChanged();
}

extern "C" LUI_API int LUI_CALL Lui_RegisterWindowsInventoryIcons(void* Provider) {
    try { return Provider && static_cast<WindowsInventory*>(Provider)->RegisterIcons(); }
    catch (...) { return 0; }
}

extern "C" LUI_API int LUI_CALL Lui_WindowsApplicationIdentity(void* Provider, const char* Id, uint32_t Length,
    wchar_t* Text, uint32_t Size) {
    try {
        return Provider && Id && Length > 0 && Length <= 24 &&
            static_cast<WindowsInventory*>(Provider)->ApplicationIdentity({Id, Length}, Text, Size);
    } catch (...) { return 0; }
}

// For native adapters only. A Luau client receives no HWND and can never
// supply one. Revalidate the live generation on each new association.
extern "C" LUI_API uint32_t LUI_CALL Lui_WindowsInventoryToken(void* Provider, HWND Window, char* Text, uint32_t Size) {
    try {
        return Provider && Window ? static_cast<WindowsInventory*>(Provider)->CopyId(Window, Text, Size) : 0;
    } catch (...) { return 0; }
}

extern "C" LUI_API HWND LUI_CALL Lui_ResolveWindowsInventory(void* Provider, const char* Id, uint32_t Length) {
    try {
        return Provider && Id && Length && Length <= 24 ?
            static_cast<WindowsInventory*>(Provider)->Resolve({Id, Length}) : nullptr;
    } catch (...) { return nullptr; }
}

extern "C" LUI_API void LUI_CALL Lui_StopWindowsInventory(void* Provider) {
    delete static_cast<WindowsInventory*>(Provider);
}
