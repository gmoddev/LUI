using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // Foreground changes already wake the inventory pump. Inspect a process
        // only on a change of identity. No keyboard hook, input synthesis or
        // cross-process window title is involved.
        [DllImport("kernel32", EntryPoint = "OpenProcess")]
        private static extern SafeProcessHandle OpenLauncherProcess(uint Access, bool Inherit, uint Id);
        [DllImport("kernel32", CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern int GetPackageFamilyName(SafeProcessHandle Process, ref uint Length, StringBuilder Name);
        [DllImport("kernel32", CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern bool QueryFullProcessImageNameW(SafeProcessHandle Process, uint Flags, StringBuilder Image, ref uint Length);
        [DllImport("user32", EntryPoint = "IsWindowVisible")]
        private static extern bool LauncherVisible(nint Window);
        [DllImport("user32", EntryPoint = "GetWindowThreadProcessId")]
        private static extern uint LauncherProcessId(nint Window, out uint Id);

        private uint LastLauncherProcess;
        private nint LastLauncherWindow;
        private bool IsLauncher;

        private static bool LauncherIdentity(uint Pid)
        {
            if (Pid == 0 || Pid == Environment.ProcessId) return false;
            using var Process = OpenLauncherProcess(0x1000, false, Pid); // PROCESS_QUERY_LIMITED_INFORMATION
            if (Process.IsInvalid) return false;
            uint Length = 128;
            var Name = new StringBuilder((int)Length);
            if (GetPackageFamilyName(Process, ref Length, Name) != 0) return false;
            string Family = Name.ToString();
            if (Family.Equals("Microsoft.Windows.StartMenuExperienceHost_cw5n1h2txyewy",
                StringComparison.OrdinalIgnoreCase)) return true;
            // Search shares a package with other system UI. Restrict it to
            // the search executable, including the Start -> Search transition.
            if (!Family.Equals("MicrosoftWindows.Client.CBS_cw5n1h2txyewy", StringComparison.OrdinalIgnoreCase))
                return false;
            Length = 1024;
            var Image = new StringBuilder((int)Length);
            return QueryFullProcessImageNameW(Process, 0, Image, ref Length) &&
                Image.ToString().EndsWith(@"\SearchHost.exe", StringComparison.OrdinalIgnoreCase);
        }

        private nint ForegroundLauncher()
        {
            nint Window = GetForegroundWindow();
            uint Pid = 0;
            if (Window != 0) LauncherProcessId(Window, out Pid);
            if (Window != LastLauncherWindow || Pid != LastLauncherProcess)
            {
                LastLauncherWindow = Window;
                LastLauncherProcess = Pid;
                IsLauncher = Window != 0 && LauncherIdentity(Pid);
            }
            return IsLauncher && Window != 0 && LauncherVisible(Window) && !IsIconic(Window)
                ? MonitorFromWindow(Window, 2) : 0;
        }

        private static bool SetLauncherOrder(Panel Bar, bool Above)
        {
            // The shell launcher can temporarily cover a fullscreen app.
            // Raise only its opted-in panel and never activate or resize it.
            const uint Flags = 0x10 | 0x02 | 0x01 | 0x200;
            if (!SetWindowPos(Bar.Window, Above ? -1 : -2, 0, 0, 0, 0, Flags)) return false;
            if (!Above && Bar.FullscreenActive) SetWindowPos(Bar.Window, 1, 0, 0, 0, 0, Flags);
            return true;
        }

        private int WatchLauncher(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || Argument(Args, 1).Type != 1) return 0;
            if (!SystemEnabled || !HasShell || !Panels.TryGetValue(Find(Args).Id, out var Bar)) return 1;
            bool Enable = Argument(Args, 1).Boolean != 0;
            if (Enable && !Bar.Registered) return 1;
            if (!Enable)
            {
                if (Bar.WithLauncher && !SetLauncherOrder(Bar, false)) return 1;
                Bar.WithLauncher = false;
                Bar.LauncherNotice = null;
            }
            Bar.FollowLauncher = Enable;
            Output = Result(1);
            return 1;
        }

        private void PumpLauncherVisibility(nint Runtime)
        {
            if (!HasShell || Panels.Count == 0) return;
            nint? Overlay = null;
            foreach (var Bar in Panels.Values)
            {
                if (!Bar.FollowLauncher) continue;
                Overlay ??= ForegroundLauncher();
                bool Above = Bar.Registered && Overlay != 0 && Bar.Display == Overlay;
                if (Above == Bar.WithLauncher || !SetLauncherOrder(Bar, Above)) continue;
                Bar.WithLauncher = Above;
                Bar.LauncherNotice = Above;
                Bar.CheckBandAt = 0;
            }
            // A listener can retire its panel. Dispatch outside the first
            // iteration and return immediately after sending a notification.
            foreach (var (Id, Bar) in Panels)
            {
                if (Bar.LauncherNotice is not bool Visible) continue;
                Value[] Arguments = [Result(Id), Result(Visible ? 1 : 0)];
                if (Lui_EmitHostSignal(Runtime, "DesktopSystem", "LauncherChanged", ref Arguments[0], 2) == 1)
                    Bar.LauncherNotice = null;
                return;
            }
        }
    }
}
