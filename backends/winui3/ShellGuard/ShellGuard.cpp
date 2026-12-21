// Standalone deliberately. Recovery must work even with no WinUI, managed
// runtime, project, responsive host, settings file or working directory.
#include <windows.h>
#include <shellapi.h>
#include <cwchar>
#include <cstdlib>

namespace {
constexpr wchar_t Marker[] = L"LUI.DesktopShell.Ready.v1";
constexpr wchar_t MemberMarker[] = L"LUI.DesktopShell.Member.v1";
constexpr wchar_t CountMarker[] = L"LUI.DesktopShell.Count.v1";
constexpr int MaxMembers = 32;
constexpr wchar_t MutexName[] = L"Local\\LUI.DesktopShell.Guard.v1";
constexpr wchar_t StopName[] = L"Local\\LUI.DesktopShell.Stop.v1";
constexpr DWORD LeaseMs = 5000;
constexpr UINT RecoveryKey = 0x511;
// Shared only for the life of the opted-in panel. Every field is a single
// naturally aligned 32-bit word. All deadlines tolerate GetTickCount wrap.
struct Control {
    LONG Version, Owner, Pulse, Guard, GuardPulse, Request, Applied, Hidden, Hotkey, Failure;
};
static_assert(sizeof(Control) == 40);

LONG Read(LONG& Field) { return InterlockedCompareExchange(&Field, 0, 0); }
void Store(LONG& Field, LONG Value) { InterlockedExchange(&Field, Value); }
constexpr bool WithinLease(DWORD Pulse, DWORD Now) { return Now - Pulse < LeaseMs; }
static_assert(WithinLease(1234, 1234 + LeaseMs - 1));
static_assert(!WithinLease(1234, 1234 + LeaseMs));
static_assert(WithinLease(0xfffffff0u, 0x10u));
static_assert(!WithinLease(0xfffffff0u, LeaseMs - 16));

bool Fresh(LONG& Field) {
    // The peer can update the mapping between these reads. Sampling the
    // clock first can turn a one-tick advance into a 49-day unsigned age.
    // Keep them sequenced even when a compiler reorders binary operands.
    const DWORD Pulse = static_cast<DWORD>(Read(Field));
    return WithinLease(Pulse, GetTickCount());
}
struct Resource {
    HANDLE Value;
    ~Resource() { if (Value) CloseHandle(Value); }
};
struct Mapping {
    Control* Data;
    ~Mapping() { if (Data) UnmapViewOfFile(Data); }
};
DWORD Pid(HWND Window) {
    DWORD Id = 0;
    if (Window) GetWindowThreadProcessId(Window, &Id);
    return Id;
}
bool IsTray(HWND Window) {
    wchar_t Name[64]{};
    if (!Window || !GetClassNameW(Window, Name, 64) ||
        (wcscmp(Name, L"Shell_TrayWnd") && wcscmp(Name, L"Shell_SecondaryTrayWnd"))) return false;
    const DWORD Shell = Pid(GetShellWindow());
    return Shell && Pid(Window) == Shell;
}
void Show(HWND Window) {
    if (IsTray(Window) && !IsWindowVisible(Window)) ShowWindowAsync(Window, SW_SHOWNA);
}
// Explorer can change WS_VISIBLE briefly while releasing an AppBar. Allow
// the animation to settle, retry without activation, and never wait on its GUI.
bool EnsureShown(HWND Window, DWORD Shell) {
    if (!Shell) return false;
    for (int Attempt = 0; Attempt < 12; ++Attempt) {
        if (Pid(Window) != Shell || !IsTray(Window)) return false;
        if (IsWindowVisible(Window)) return true;
        if (Attempt % 3 == 0) Show(Window);
        Sleep(65);
    }
    return Pid(Window) == Shell && IsTray(Window) && IsWindowVisible(Window);
}
BOOL CALLBACK RestoreTray(HWND Window, LPARAM) {
    if (!IsWindowVisible(Window)) Show(Window);
    return TRUE;
}
BOOL CALLBACK CheckTray(HWND Window, LPARAM Argument) {
    if (IsTray(Window) && !IsWindowVisible(Window))
        *reinterpret_cast<bool*>(Argument) = false;
    return TRUE;
}
int Restore() {
    Resource Stop{OpenEventW(EVENT_MODIFY_STATE, FALSE, StopName)};
    if (Stop.Value) SetEvent(Stop.Value);
    // This path has no dependency on the panel or guard being alive.
    Resource Lock{OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, MutexName)};
    bool Acknowledged = false;
    if (Lock.Value) {
        const DWORD State = WaitForSingleObject(Lock.Value, 1100);
        if (State == WAIT_OBJECT_0 || State == WAIT_ABANDONED) {
            Acknowledged = Stop.Value && State == WAIT_OBJECT_0;
            ReleaseMutex(Lock.Value);
        }
    }
    // A watcher normally restores every tray it hid. In the emergency
    // path those HWNDs may be unknown. Verify all current Explorer bars,
    // including any secondary tray missed during a shell transition.
    for (int Attempt = 0; Attempt < 12; ++Attempt) {
        if (!Acknowledged && Attempt % 3 == 0) EnumWindows(RestoreTray, 0);
        bool Ready = IsTray(FindWindowW(L"Shell_TrayWnd", nullptr));
        if (EnumWindows(CheckTray, reinterpret_cast<LPARAM>(&Ready)) && Ready) return 0;
        Acknowledged = false;
        Sleep(65);
    }
    return IsTray(FindWindowW(L"Shell_TrayWnd", nullptr)) ? 5 : 4;
}

struct Search {
    DWORD Wanted;
    HWND Owner = nullptr;
    int Count = 0;
};
BOOL CALLBACK OwnerWindow(HWND Window, LPARAM Argument) {
    auto& Match = *reinterpret_cast<Search*>(Argument);
    if (!GetPropW(Window, Marker) || !IsWindowVisible(Window) || IsIconic(Window)) return TRUE;
    const DWORD Id = Pid(Window);
    if (Id && (!Match.Wanted || Id == Match.Wanted) &&
        reinterpret_cast<ULONG_PTR>(GetPropW(Window, Marker)) == Id) {
        Match.Owner = Window;
        ++Match.Count;
    }
    return TRUE;
}
// A clipped auto-hide HWND can extend onto the monitor below it. Its
// topmost physical row still falls on its own display at both edge states.
HMONITOR DisplayOf(HWND Window) {
    RECT Bounds{};
    if (!GetWindowRect(Window, &Bounds)) return nullptr;
    return MonitorFromPoint(POINT{Bounds.left + (Bounds.right - Bounds.left) / 2, Bounds.top},
        MONITOR_DEFAULTTONEAREST);
}
struct Target {
    HMONITOR Display;
    HWND Tray = nullptr;
};
BOOL CALLBACK MatchTray(HWND Window, LPARAM Argument) {
    auto& Match = *reinterpret_cast<Target*>(Argument);
    if (!IsTray(Window) || DisplayOf(Window) != Match.Display) return TRUE;
    Match.Tray = Window;
    return FALSE;
}
HWND FindTray(HMONITOR Display) {
    Target Match{Display};
    EnumWindows(MatchTray, reinterpret_cast<LPARAM>(&Match));
    return Match.Tray;
}
bool Fits(HWND Window, HMONITOR Display, LONG Mode = 0) {
    RECT Bounds{};
    MONITORINFO Info{sizeof(Info)};
    if (!GetMonitorInfoW(Display, &Info) || !GetWindowRect(Window, &Bounds)) return false;
    const RECT& Screen = Info.rcMonitor;
    // The Explorer work-area reservation may survive hiding it. Do not
    // suppress it if another bar still owns the display's bottom edge.
    if (Mode == 1 && Bounds.bottom != Screen.bottom) return false;
    if (Mode == 2 && Bounds.bottom != Screen.bottom &&
        (Bounds.bottom < Screen.bottom || Bounds.top < Screen.bottom - 16)) return false;
    return Bounds.left == Screen.left && Bounds.right == Screen.right &&
        Bounds.bottom > Screen.top && Bounds.top < Screen.bottom &&
        Bounds.bottom - Bounds.top >= 20 && Bounds.bottom - Bounds.top <= 512;
}

struct Member {
    HWND Panel = nullptr, Tray = nullptr;
    HMONITOR Display = nullptr;
    DWORD LastHide = 0;
    bool DidHide = false;
};
struct Cohort {
    Member Items[MaxMembers]{};
    int Size = 1;
    DWORD Host = 0, Explorer = 0;

    bool Complete() const {
        auto Count = reinterpret_cast<ULONG_PTR>(GetPropW(Items[0].Panel, CountMarker));
        // Earlier hosts have only the original single-window marker.
        return Count ? Count == static_cast<ULONG_PTR>(Size) : Size == 1;
    }
    bool Healthy(LONG Mode) const {
        if (!Complete() || Pid(GetShellWindow()) != Explorer) return false;
        for (int I = 0; I < Size; ++I) {
            const auto& Item = Items[I];
            if (Pid(Item.Panel) != Host || !IsWindowVisible(Item.Panel) || IsIconic(Item.Panel) ||
                DisplayOf(Item.Panel) != Item.Display || !Fits(Item.Panel, Item.Display, Mode)) return false;
            if (I && GetPropW(Item.Panel, MemberMarker) != Items[0].Panel) return false;
            if (Item.Tray && (Pid(Item.Tray) != Explorer || !IsTray(Item.Tray) ||
                    DisplayOf(Item.Tray) != Item.Display)) return false;
        }
        return true;
    }
};
BOOL CALLBACK CollectMember(HWND Window, LPARAM Argument) {
    auto& Set = *reinterpret_cast<Cohort*>(Argument);
    if (GetPropW(Window, MemberMarker) != Set.Items[0].Panel || Pid(Window) != Set.Host) return TRUE;
    if (Set.Size >= MaxMembers) return FALSE;
    Set.Items[Set.Size++].Panel = Window;
    return TRUE;
}
bool Collect(Cohort& Set, HWND Owner, DWORD HostId) {
    Set.Items[0].Panel = Owner;
    Set.Host = HostId;
    Set.Explorer = Pid(GetShellWindow());
    if (!Set.Explorer || !EnumWindows(CollectMember, reinterpret_cast<LPARAM>(&Set)) || !Set.Complete()) return false;
    bool HasTray = false;
    for (int I = 0; I < Set.Size; ++I) {
        auto& Item = Set.Items[I];
        Item.Display = DisplayOf(Item.Panel);
        if (!Item.Display) return false;
        for (int J = 0; J < I; ++J) if (Set.Items[J].Display == Item.Display) return false;
        // Windows can be configured to show a taskbar on only one monitor.
        Item.Tray = FindTray(Item.Display);
        HasTray = HasTray || Item.Tray != nullptr;
    }
    return HasTray && Set.Healthy(0);
}

Cohort* Watched = nullptr;
HANDLE StopEvent = nullptr;
bool RevealRequested = false;
void CALLBACK OnShow(HWINEVENTHOOK, DWORD, HWND Window, LONG Object, LONG Child, DWORD, DWORD) {
    if (Object != OBJID_WINDOW || Child != CHILDID_SELF || !Watched) return;
    for (int I = 0; I < Watched->Size; ++I) {
        if (Window == Watched->Items[I].Tray) { RevealRequested = true; return; }
    }
    if (!IsTray(Window)) return;
    for (int I = 0; I < Watched->Size; ++I) {
        // A recreated bar must never inherit the previous HWND's suppression.
        if (DisplayOf(Window) == Watched->Items[I].Display) SetEvent(StopEvent);
    }
}

int Watch(DWORD Wanted, LONG Mode, bool Status) {
    Search Match{Wanted};
    EnumWindows(OwnerWindow, reinterpret_cast<LPARAM>(&Match));
    if (Match.Count != 1) return 6;
    HWND Owner = Match.Owner;
    DWORD HostId = Pid(Owner);
    Resource Host{OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, HostId)};
    if (!Host.Value) return 6;
    wchar_t Name[100]{};
    swprintf_s(Name, L"Local\\LUI.DesktopShell.v1.%lu", HostId);
    Resource Shared{OpenFileMappingW(FILE_MAP_WRITE | FILE_MAP_READ, FALSE, Name)};
    if (!Shared.Value) return 6;
    Mapping View{static_cast<Control*>(MapViewOfFile(Shared.Value, FILE_MAP_WRITE | FILE_MAP_READ, 0, 0, sizeof(Control)))};
    if (!View.Data) return 6;
    auto& State = *View.Data;
    if (Read(State.Version) != 1 || Read(State.Owner) != static_cast<LONG>(HostId) || !Fresh(State.Pulse)) return 6;
    Cohort Set{};
    if (Status) {
        const LONG Applied = Read(State.Applied);
        if (!Read(State.Guard)) return 0;
        if (!Read(State.Hidden) || !Fresh(State.GuardPulse) ||
            Read(State.Request) != Applied || !Applied) return 13;
        if (!Collect(Set, Owner, HostId) || !Set.Healthy(Applied)) return 13;
        for (int I = 0; I < Set.Size; ++I)
            if (Set.Items[I].Tray && IsWindowVisible(Set.Items[I].Tray)) return 13;
        return Applied == 2 ? 12 : 11;
    }
    Resource Lock{CreateMutexW(nullptr, TRUE, MutexName)};
    if (!Lock.Value) return 7;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!Read(State.Guard) || !Fresh(State.GuardPulse)) return 7;
        Store(State.Request, Mode);
        return 0;
    }
    Resource Stop{CreateEventW(nullptr, TRUE, FALSE, StopName)};
    if (!Stop.Value) return 7;
    StopEvent = Stop.Value;
    if (!Collect(Set, Owner, HostId)) return 4;
    const DWORD Explorer = Set.Explorer;
    bool Hotkey = RegisterHotKey(nullptr, RecoveryKey, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, VK_F11) != FALSE;
    HWINEVENTHOOK Hook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, OnShow, Explorer, 0,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    Watched = &Set;
    Store(State.Failure, 0);
    Store(State.Hotkey, Hotkey ? 1 : 0);
    Store(State.GuardPulse, static_cast<LONG>(GetTickCount()));
    Store(State.Guard, static_cast<LONG>(GetCurrentProcessId()));
    Store(State.Request, Mode);
    DWORD WaitingSince = GetTickCount();
    LONG LastRequest = Mode;
    int Result = 0;
    HANDLE Objects[]{Stop.Value, Host.Value};
    for (;;) {
        Store(State.GuardPulse, static_cast<LONG>(GetTickCount()));
        MSG Message{};
        for (int I = 0; I < 32 && PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE); ++I) {
            if ((Message.message == WM_HOTKEY && Message.wParam == RecoveryKey) || Message.message == WM_QUIT)
                SetEvent(StopEvent);
            else DispatchMessageW(&Message);
        }
        LONG Request = Read(State.Request);
        if (WaitForSingleObject(Stop.Value, 0) != WAIT_TIMEOUT || !Request) break;
        if (WaitForSingleObject(Host.Value, 0) != WAIT_TIMEOUT || !Fresh(State.Pulse) || !IsWindowVisible(Owner)
            || IsIconic(Owner) || Pid(Owner) != HostId || !GetPropW(Owner, Marker) ||
            (Request != 1 && Request != 2) || Read(State.Guard) != static_cast<LONG>(GetCurrentProcessId())) {
            Result = 8;
            break;
        }
        if (LastRequest != Request) { WaitingSince = GetTickCount(); LastRequest = Request; }
        if (Read(State.Applied) != Request) {
            Store(State.Hidden, 0);
            if (GetTickCount() - WaitingSince > LeaseMs) { Result = 9; break; }
        } else {
            // All participants must be ready before the first hide. Any
            // layout or lifetime mismatch ends the entire lease.
            if (!Set.Healthy(Request)) { Result = 9; break; }
            bool AllHidden = true;
            for (int I = 0; I < Set.Size; ++I) {
                auto& Item = Set.Items[I];
                if (!Item.Tray || !IsWindowVisible(Item.Tray)) continue;
                AllHidden = false;
                if (WaitForSingleObject(Stop.Value, 0) != WAIT_TIMEOUT || Read(State.Request) != Request) break;
                if (!Item.DidHide || RevealRequested || GetTickCount() - Item.LastHide >= 200) {
                    if (!ShowWindowAsync(Item.Tray, SW_HIDE)) { Result = 10; break; }
                    Item.LastHide = GetTickCount();
                    Item.DidHide = true;
                }
            }
            if (Result != 0) break;
            Store(State.Hidden, AllHidden ? 1 : 0);
            if (AllHidden) WaitingSince = GetTickCount();
            else if (GetTickCount() - WaitingSince > LeaseMs) { Result = 10; break; }
            RevealRequested = false;
        }
        MsgWaitForMultipleObjectsEx(2, Objects, !Read(State.Hidden) ? 45 : 250,
            QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
    Watched = nullptr;
    if (Hook) UnhookWinEvent(Hook);
    if (Hotkey) UnregisterHotKey(nullptr, RecoveryKey);
    Store(State.Request, 0);
    Store(State.Hidden, 0);
    Store(State.Hotkey, 0);
    // Queue every restore before waiting on any single animation. A slow
    // monitor must not leave another display inaccessible.
    for (int I = 0; I < Set.Size; ++I) {
        HWND Tray = Set.Items[I].Tray;
        if (Tray && Pid(Tray) == Explorer && IsTray(Tray)) ShowWindowAsync(Tray, SW_SHOWNA);
    }
    for (int I = 0; I < Set.Size; ++I) {
        HWND Tray = Set.Items[I].Tray;
        if (Tray && Pid(Tray) == Explorer && IsTray(Tray) && !EnsureShown(Tray, Explorer)) Result = 5;
    }
    Store(State.Failure, Result);
    Store(State.Guard, 0);
    ReleaseMutex(Lock.Value);
    return Result;
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int Count = 0;
    wchar_t** Args = CommandLineToArgvW(GetCommandLineW(), &Count);
    if (!Args || Count < 1) return 2;
    int Result = 2;
    const wchar_t* Command = Count > 1 ? Args[1] : L"enable";
    if (!_wcsicmp(Command, L"enable") || !_wcsicmp(Command, L"restore")) Result = Restore();
    else {
        DWORD Wanted = Count == 3 ? wcstoul(Args[2], nullptr, 10) : 0;
        if (Count <= 3 && (Count != 3 || Wanted)) {
            if (!_wcsicmp(Command, L"disable") || !_wcsicmp(Command, L"autohide")) Result = Watch(Wanted, 2, false);
            else if (!_wcsicmp(Command, L"fixed")) Result = Watch(Wanted, 1, false);
            else if (!_wcsicmp(Command, L"status")) Result = Watch(Wanted, 0, true);
            else if (!_wcsicmp(Command, L"wait-auto") || !_wcsicmp(Command, L"wait-fixed")) {
                const int Expected = !_wcsicmp(Command, L"wait-auto") ? 12 : 11;
                const DWORD Start = GetTickCount();
                int Confirmations = 0;
                do {
                    Result = Watch(Wanted, 0, true);
                    // The first SETPOS broadcast can make Explorer visible
                    // again briefly, while its auto-hide animation finishes.
                    Confirmations = Result == Expected ? Confirmations + 1 : 0;
                    if (Confirmations == 6) { Result = 0; break; }
                    if (Result == 6) break;
                    Sleep(65);
                    Result = 9;
                } while (GetTickCount() - Start < LeaseMs + 1000);
                if (Result != 0) Restore();
            }
        }
    }
    LocalFree(Args);
    return Result;
}
