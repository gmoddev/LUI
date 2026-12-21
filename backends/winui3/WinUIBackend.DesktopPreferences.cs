using Microsoft.Win32;
using Microsoft.Win32.SafeHandles;
using System.Runtime.InteropServices;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // Only a fixed set of non-identifying desktop preferences is visible
        // to the caller. No registry paths, values or handles cross the ABI.
        private const string Explorer = @"Software\Microsoft\Windows\CurrentVersion\Explorer";
        private const string Advanced = Explorer + @"\Advanced";
        private const string Accent = Explorer + @"\Accent";
        private const string Personalize = @"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize";
        private const string SearchSettings = @"Software\Microsoft\Windows\CurrentVersion\Search";
        private const string ClockSettings = @"Control Panel\International";
        private const string Policy = @"Software\Policies\Microsoft\Windows\Explorer";

        [DllImport("advapi32", ExactSpelling = true)]
        private static extern int RegNotifyChangeKeyValue(SafeRegistryHandle Key, bool Subtree, uint Filter,
            SafeWaitHandle Event, bool Asynchronous);

        private sealed class PreferenceWatch(RegistryKey Key, bool Tree = false) : IDisposable
        {
            private readonly AutoResetEvent Event = new(false);
            public bool Arm() => RegNotifyChangeKeyValue(Key.Handle, Tree, Tree ? 5u : 4u, Event.SafeWaitHandle, true) == 0;
            public bool Signaled() => Event.WaitOne(0);
            public void Dispose() { Key.Dispose(); Event.Dispose(); }
        }

        private readonly List<PreferenceWatch> Watches = new();
        private bool PreferencesEnabled, PreferencesPending;
        private long NextPreferenceCheck;

        private static bool PreferenceError(Exception Error) =>
            Error is UnauthorizedAccessException or IOException or System.Security.SecurityException;

        private void Watch(RegistryKey Hive, string Key)
        {
            try
            {
                if (Hive.OpenSubKey(Key, false) is not { } Opened) return;
                var Item = new PreferenceWatch(Opened);
                if (Item.Arm()) Watches.Add(Item);
                else Item.Dispose();
            }
            catch (Exception Error) when (PreferenceError(Error)) { }
        }

        public void RegisterPreferences(nint Runtime, bool Granted)
        {
            Register(Runtime, "DesktopPreferences", "Read",
                "(Self: DesktopPreferences, Key: string) -> number", ReadPreference);
            if (Lui_RegisterHostSignal(Runtime, "DesktopPreferences", "Changed", "Signal") != 1)
                throw new InvalidOperationException("[LUI:DesktopPreferences] Signal registration failed");
            if (!Granted) return;
            PreferencesEnabled = true;
            Watch(Registry.CurrentUser, Advanced);
            Watch(Registry.CurrentUser, Accent);
            Watch(Registry.CurrentUser, SearchSettings);
            Watch(Registry.CurrentUser, ClockSettings);
            Watch(Registry.CurrentUser, Personalize);
            Watch(Registry.CurrentUser, Policy);
            Watch(Registry.LocalMachine, Policy);
        }

        public void StopPreferences()
        {
            PreferencesEnabled = false;
            foreach (var Item in Watches) Item.Dispose();
            Watches.Clear();
        }

        public void PumpPreferences(nint Runtime)
        {
            if (!PreferencesEnabled || Environment.TickCount64 < NextPreferenceCheck) return;
            NextPreferenceCheck = Environment.TickCount64 + 200;
            for (int I = Watches.Count - 1; I >= 0; --I)
            {
                var Watch = Watches[I];
                if (!Watch.Signaled()) continue;
                PreferencesPending = true;
                if (Watch.Arm()) continue;
                Watch.Dispose();
                Watches.RemoveAt(I);
            }
            if (!PreferencesPending) return;
            Value Empty = default;
            PreferencesPending = Lui_EmitHostSignal(Runtime, "DesktopPreferences", "Changed", ref Empty, 0) != 1;
        }

        private static int? ReadSetting(string Key, string Name, RegistryKey? Hive = null)
        {
            try
            {
                using var Subkey = (Hive ?? Registry.CurrentUser).OpenSubKey(Key, false);
                return Subkey?.GetValue(Name, null, RegistryValueOptions.DoNotExpandEnvironmentNames) as int?;
            }
            catch (Exception Error) when (PreferenceError(Error)) { return null; }
        }

        private static int ColorSetting(string Name)
        {
            if (ReadSetting(Accent, Name) is not int Raw) return -1;
            return ((Raw & 255) << 16) | (Raw & 0xff00) | ((Raw >> 16) & 255);
        }

        private static int IconPreference()
        {
            // Policy and per-user settings encode Never and When full differently.
            const string Name = "ConfigureTaskbarSmallButtonBehavior";
            int? Setting = ReadSetting(Policy, Name, Registry.LocalMachine) ?? ReadSetting(Policy, Name);
            return Setting switch { 0 => 0, 1 => 2, 2 => 1, _ => ReadSetting(Advanced, "IconSizePreference") ?? 2 };
        }

        private static int PanelMetric(bool Edge)
        {
            if (FindWindow("Shell_TrayWnd", null) == 0) return -1;
            var Data = new AppBarData { Size = (uint)Marshal.SizeOf<AppBarData>() };
            if (SHAppBarMessage(5, ref Data) == 0) return -1; // ABM_GETTASKBARPOS
            if (Edge) return (int)Data.Edge;
            int Depth = Data.Edge is 0 or 2 ? Data.Bounds.Right - Data.Bounds.Left : Data.Bounds.Bottom - Data.Bounds.Top;
            nint Monitor = MonitorFromRect(ref Data.Bounds, 2);
            double Scale = DisplayScale(Monitor, Data.Window);
            return Scale > 0 && Depth > 0 ? (int)Math.Round(Depth / Scale) : -1;
        }

        private int ReadPreference(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result(-1);
            if (Count != 1 || Argument(Args, 0).Type != 3) return 0;
            var Raw = Argument(Args, 0);
            if (!PreferencesEnabled || Raw.Text == 0 || Raw.TextLength is 0 or > 32) return 1;
            string? Name = Marshal.PtrToStringUTF8(Raw.Text, (int)Raw.TextLength);
            Output = Result(Name switch
            {
                "PanelAlignment" => ReadSetting(Advanced, "TaskbarAl") ?? 1,
                "Combine" => ReadSetting(Advanced, "TaskbarGlomLevel") ?? 0,
                "AllDisplays" => ReadSetting(Advanced, "MMTaskbarEnabled") ?? 1,
                "CombineSecondary" => ReadSetting(Advanced, "MMTaskbarGlomLevel") ?? ReadSetting(Advanced, "TaskbarGlomLevel") ?? 0,
                "LastActive" => ReadSetting(Advanced, "LastActiveClick") ?? 0,
                "TaskView" => ReadSetting(Advanced, "ShowTaskViewButton") ?? 1,
                "Widgets" => ReadSetting(Advanced, "TaskbarDa") ?? 1,
                "Search" => ReadSetting(SearchSettings, "SearchboxTaskbarMode") ?? 1,
                "ShowDesktop" => ReadSetting(Advanced, "TaskbarSd") ?? 1,
                "ShowClock" => ReadSetting(Advanced, "ShowSystrayDateTimeValue") ?? 1,
                "Seconds" => ReadSetting(Advanced, "ShowSecondsInSystemClock") ?? 0,
                "ShortClock" => ReadSetting(Advanced, "ShowShortenedDateTime") ?? 0,
                "Recent" => ReadSetting(Advanced, "Start_TrackDocs") ?? 1,
                "Attention" => ReadSetting(Advanced, "TaskbarFlashing") ?? 1,
                "Badges" => ReadSetting(Advanced, "TaskbarBadges") ?? 1,
                "PanelEdge" => PanelMetric(true),
                "PanelThickness" => PanelMetric(false),
                "SmallButtons" => IconPreference(),
                "SystemLight" => ReadSetting(Personalize, "SystemUsesLightTheme") ?? -1,
                "PanelTint" => ReadSetting(Personalize, "ColorPrevalence") == 1 ? ColorSetting("StartColorMenu") : -1,
                "Accent" => ColorSetting("AccentColorMenu"),
                _ => -1
            });
            return 1;
        }
    }
}
