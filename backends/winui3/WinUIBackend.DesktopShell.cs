using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // See ShellGuard/ShellGuard.cpp. The in-memory handshake expires with
        // the session. No saved setting can suppress a bar at application start.
        private const string SurfaceMarker = "LUI.DesktopShell.Ready.v1";
        private const string MemberMarker = "LUI.DesktopShell.Member.v1", CountMarker = "LUI.DesktopShell.Count.v1";
        private readonly Dictionary<int, nint> ShellMembers = new();
        private const int OwnerPulse = 8, GuardPid = 12, GuardPulse = 16, RequestedMode = 20,
            AcceptedMode = 24, TrayHidden = 28, RecoveryShortcut = 32, GuardFailure = 36;
        private static readonly string GuardFile = Path.Combine(AppContext.BaseDirectory, "LuiShellGuard.exe");

        // Both processes use the same 32-bit Win32 uptime clock. A managed
        // runtime can otherwise change whether sleep time counts as uptime.
        [DllImport("kernel32", EntryPoint = "GetTickCount", ExactSpelling = true)]
        private static extern int ShellClock();

        private static bool GuardExpired(MemoryMappedViewAccessor View, int Guard, int Pulse, int Now) =>
            unchecked((uint)(Now - Pulse)) > 3500 &&
            View.ReadInt32(GuardPid) == Guard && View.ReadInt32(GuardPulse) == Pulse;

        [DllImport("user32", CharSet=CharSet.Unicode, ExactSpelling=true)]
        private static extern bool SetPropW(nint Window, string Key, nint Data);
        [DllImport("user32", CharSet=CharSet.Unicode, ExactSpelling=true)]
        private static extern nint RemovePropW(nint Window, string Key);

        private MemoryMappedFile? ShellMap;
        private MemoryMappedViewAccessor? ShellView;
        private bool ShellAccess;
        private int ShellOwner, LastMode, LastGuard, LastFailure, LastCheck;
        private bool LastTrayHidden;
        private nint ShellWindow;
        private Process? GuardLaunch;

        public void RegisterShell(nint Runtime, bool Granted)
        {
            const string Service = "DesktopShell";
            Register(Runtime, Service, "Watch", "(Self: DesktopShell, Owner: string, Enabled: boolean) -> number", WatchShell);
            Register(Runtime, Service, "Command", "(Self: DesktopShell, Owner: string, Command: string) -> number", CommandShell);
            Register(Runtime, Service, "Accept", "(Self: DesktopShell, Owner: string, Mode: number) -> number", AcceptShell);
            Register(Runtime, Service, "Read", "(Self: DesktopShell, Owner: string, Field: number) -> number", ReadShell);
            if (Lui_RegisterHostSignal(Runtime, Service, "Changed", "Signal<number>") != 1 ||
                Lui_RegisterHostSignal(Runtime, Service, "Heartbeat", "Signal<number>") != 1)
                throw new InvalidOperationException("[LUI:DesktopShell] Signal registration failed");
            ShellAccess = Granted && File.Exists(GuardFile);
        }

        private int WatchShell(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || Argument(Args, 1).Type != 1) return 0;
            var (Id, Target) = Find(Args);
            if (!ShellAccess || Target is not { } Window) return 1;
            if (Argument(Args, 1).Boolean == 0)
            {
                RemoveShellPanel(Id);
                Output = Result(1);
                return 1;
            }
            if (!Panels.TryGetValue(Id, out var Bar) || !Bar.Registered || !Target.Visible ||
                IsIconic(Bar.Window) || FindWindow("Shell_TrayWnd", null) == 0) return 1;
            if (ShellOwner == Id || ShellMembers.ContainsKey(Id)) { Output = Result(1); return 1; }
            if (ShellView != null)
            {
                // Only panels explicitly enrolled by this runtime participate.
                // Never grow the set while an existing watcher is suppressing bars.
                if (ShellView.ReadInt32(GuardPid) != 0 || ShellView.ReadInt32(RequestedMode) != 0 ||
                    ShellMembers.Count >= 31 || ShellWindow == 0 || !SetPropW(Bar.Window, MemberMarker, ShellWindow)) return 1;
                if (!SetPropW(ShellWindow, CountMarker, ShellMembers.Count + 2))
                {
                    RemovePropW(Bar.Window, MemberMarker);
                    return 1;
                }
                ShellMembers.Add(Id, Bar.Window);
                Output = Result(1);
                return 1;
            }
            try
            {
                int Pid = Environment.ProcessId;
                ShellMap = MemoryMappedFile.CreateNew(@"Local\LUI.DesktopShell.v1." + Pid, 40, MemoryMappedFileAccess.ReadWrite);
                ShellView = ShellMap.CreateViewAccessor(0, 40, MemoryMappedFileAccess.ReadWrite);
                ShellView.Write(0, 1);
                ShellView.Write(4, Pid);
                ShellView.Write(OwnerPulse, ShellClock());
                ShellWindow = Window.Handle;
                if (ShellWindow != Bar.Window || !SetPropW(ShellWindow, CountMarker, 1) || !SetPropW(ShellWindow, SurfaceMarker, Pid)) { StopShell(); return 1; }
                ShellOwner = Id;
                Output = Result(1);
            }
            catch (Exception) { StopShell(); }
            return 1;
        }

        private void RemoveShellPanel(int Id)
        {
            if (ShellOwner == Id) { StopShell(); return; }
            if (!ShellMembers.Remove(Id, out var Window)) return;
            ShellView?.Write(RequestedMode, 0);
            RemovePropW(Window, MemberMarker);
            if (ShellWindow != 0) SetPropW(ShellWindow, CountMarker, ShellMembers.Count + 1);
        }

        private bool MembersReady(int Mode)
        {
            foreach (var (Id, Handle) in ShellMembers)
            {
                if (!Panels.TryGetValue(Id, out var Member) || !Member.Registered || Handle != Member.Window ||
                    IsIconic(Handle) || !Windows.TryGetValue(Id, out var Entry) || Entry.Target is not { Visible: true } ||
                    (Mode > 0 && (Mode == 2) != (Member.RevealPixels > 0))) return false;
            }
            return true;
        }

        private bool LaunchGuard(string Command)
        {
            try
            {
                if (!ShellAccess || !File.Exists(GuardFile)) return false;
                var Info = new ProcessStartInfo(GuardFile) { UseShellExecute = false, CreateNoWindow = true,
                    WorkingDirectory = AppContext.BaseDirectory };
                Info.ArgumentList.Add(Command);
                if (Command != "enable") Info.ArgumentList.Add(Environment.ProcessId.ToString());
                var Child = Process.Start(Info);
                if (Child == null) return false;
                GuardLaunch?.Dispose();
                GuardLaunch = Child;
                return true;
            }
            catch (Exception) { return false; }
        }

        private int CommandShell(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || Argument(Args, 1).Type != 3) return 0;
            var Raw = Argument(Args, 1);
            if (!ShellAccess || ShellView == null || Find(Args).Id != ShellOwner || Raw.Text == 0 ||
                Raw.TextLength is 0 or > 12) return 1;
            var Command = Marshal.PtrToStringUTF8(Raw.Text, (int)Raw.TextLength);
            if (Command == "Restore")
            {
                ShellView.Write(RequestedMode, 0);
                Output = Result(LaunchGuard("enable") || LastMode != 0 ? 1 : 0);
            }
            else if (Command is "AutoHide" or "Fixed")
            {
                if (!Panels.TryGetValue(ShellOwner, out var Bar) || !Bar.Registered || IsIconic(Bar.Window) || !MembersReady(0)) return 1;
                if (ShellView.ReadInt32(GuardPid) != 0)
                {
                    ShellView.Write(RequestedMode, Command == "AutoHide" ? 2 : 1);
                    Output = Result(1);
                }
                else if (LaunchGuard(Command == "AutoHide" ? "disable" : "fixed")) Output = Result(1);
            }
            return 1;
        }

        private int AcceptShell(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || !Integer(Args, 1, out int Mode) || Mode is < 0 or > 2) return 0;
            if (ShellView == null || Find(Args).Id != ShellOwner) return 1;
            if (Mode != 0 && (Mode != ShellView.ReadInt32(RequestedMode) || ShellView.ReadInt32(GuardPid) == 0 ||
                !Panels.TryGetValue(ShellOwner, out var Bar) || !Bar.Registered || IsIconic(ShellWindow) ||
                (Mode == 2) != (Bar.RevealPixels > 0) || !MembersReady(Mode))) return 1;
            if (Mode == 0) ShellView.Write(RequestedMode, 0);
            ShellView.Write(OwnerPulse, ShellClock());
            ShellView.Write(AcceptedMode, Mode);
            Output = Result(1);
            return 1;
        }

        private int ReadShell(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result(-1);
            if (Count != 2 || !Integer(Args, 1, out int Field)) return 0;
            if (ShellView == null || Find(Args).Id != ShellOwner) return 1;
            Output = Result(Field switch {
                0 => ShellView.ReadInt32(AcceptedMode), 1 => ShellView.ReadInt32(TrayHidden),
                2 => ShellView.ReadInt32(RecoveryShortcut), 3 => LastFailure, _ => -1 });
            return 1;
        }

        public void PumpShell(nint Runtime)
        {
            var View = ShellView;
            if (View == null) return;
            int Guard = View.ReadInt32(GuardPid);
            int Mode = View.ReadInt32(RequestedMode);
            int Failure = View.ReadInt32(GuardFailure);
            bool Hidden = Guard != 0 && View.ReadInt32(TrayHidden) != 0;
            if (Hidden != LastTrayHidden)
            {
                // An animated Explorer bar can still cover the edge while
                // its AppBar replacement is first negotiating the work area.
                LastTrayHidden = Hidden;
                if (Hidden)
                {
                    if (Panels.TryGetValue(ShellOwner, out var Owner)) Owner.CheckBandAt = 0;
                    foreach (int Id in ShellMembers.Keys)
                        if (Panels.TryGetValue(Id, out var Member)) Member.CheckBandAt = 0;
                }
            }
            if (GuardLaunch is { HasExited: true } Child)
            {
                if (Child.ExitCode != 0 && Mode == 0) Failure = Child.ExitCode;
                Child.Dispose();
                GuardLaunch = null;
            }
            // Read the cross-process timestamp before the clock. Otherwise a
            // concurrent heartbeat can appear to be almost one full wrap old.
            // Revalidate both fields before declaring a timeout.
            int Pulse = Guard != 0 ? View.ReadInt32(GuardPulse) : 0;
            int Now = ShellClock();
            if (Guard != 0 && GuardExpired(View, Guard, Pulse, Now))
            {
                // Reciprocal recovery if the independent process disappears.
                View.Write(RequestedMode, 0);
                View.Write(GuardPid, 0);
                View.Write(TrayHidden, 0);
                View.Write(RecoveryShortcut, 0);
                Guard = Mode = 0;
                Failure = 8;
                LaunchGuard("enable");
            }
            if (Guard != 0 && (!Panels.TryGetValue(ShellOwner, out var Bar) || !Bar.Registered ||
                IsIconic(ShellWindow) || !MembersReady(0) || Mode is < 0 or > 2))
            {
                Mode = 0;
                View.Write(RequestedMode, 0);
            }
            if (Guard == 0) Mode = 0;
            if (LastGuard != Guard && Guard != 0) LastFailure = 0;
            LastGuard = Guard;
            // After handoff, only the Luau consumer can renew this lease.
            // Pumping native messages alone is insufficient evidence of health.
            if (Guard == 0 || Mode == 0) View.Write(OwnerPulse, Now);
            Value State = Result(Mode);
            if (Mode == LastMode && (Failure == 0 || Failure == LastFailure))
            {
                // A recurring task.delay keeps the general Luau scheduler busy.
                // Request acknowledgement from the application on the existing
                // idle pump. Merely emitting this signal never renews the lease.
                if (Mode != 0 && unchecked((uint)(Now - LastCheck)) >= 750 &&
                    Lui_EmitHostSignal(Runtime, "DesktopShell", "Heartbeat", ref State, 1) == 1)
                    LastCheck = Now;
                return;
            }
            if (Lui_EmitHostSignal(Runtime, "DesktopShell", "Changed", ref State, 1) == 1)
            {
                LastMode = Mode;
                LastCheck = Now;
                LastFailure = Failure;
            }
        }

        public void StopShell()
        {
            foreach (nint Handle in ShellMembers.Values) RemovePropW(Handle, MemberMarker);
            ShellMembers.Clear();
            if (ShellWindow != 0)
            {
                RemovePropW(ShellWindow, SurfaceMarker);
                RemovePropW(ShellWindow, CountMarker);
            }
            if (ShellView != null)
            {
                ShellView.Write(RequestedMode, 0);
                ShellView.Write(AcceptedMode, 0);
                ShellView.Dispose();
                ShellView = null;
            }
            ShellMap?.Dispose();
            ShellMap = null;
            GuardLaunch?.Dispose();
            GuardLaunch = null;
            ShellWindow = 0;
            LastTrayHidden = false;
            ShellOwner = LastMode = LastGuard = LastFailure = 0;
        }
    }
}
