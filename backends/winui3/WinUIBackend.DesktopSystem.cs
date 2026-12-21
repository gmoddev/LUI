using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using Windows.Networking.Connectivity;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    // Optional desktop integrations. Roles are deliberately finite. A client
    // never supplies a key sequence, URI, executable name or command line.
    protected sealed partial class DesktopMetrics
    {
        private bool SystemEnabled, HasShell, ClockRequested, SecondsRequested, StatusRequested;
        private long LastClock = -1, NextSound, NextNetwork;
        private string Network = "", Volume = "", Power = "";
        private bool StatusPending, ClockPending, Listening;
        private int NetworkDirty;
        private Task<string>? NetworkJob, SoundJob;

        [StructLayout(LayoutKind.Sequential)]
        private struct PowerStatus
        {
            public byte AC, Flags, Percentage, EnergySaver;
            public uint Remaining, Full;
        }

        [DllImport("kernel32")] private static extern bool GetSystemPowerStatus(out PowerStatus Status);
        [DllImport("user32")] private static extern short GetAsyncKeyState(int Key);
        [DllImport("user32")] private static extern bool GetCursorPos(out Point Position);
        [DllImport("user32")] private static extern uint SendInput(uint Count, [In] KeyInput[] Events, int Size);
        [StructLayout(LayoutKind.Explicit, Size = 40)]
        private struct KeyInput
        {
            [FieldOffset(0)] public uint Type;
            [FieldOffset(8)] public ushort Key;
            [FieldOffset(12)] public uint Flags;
        }

        public bool HasDesktopWheel => SystemEnabled;

        public void RegisterSystem(nint Runtime, bool Granted)
        {
            const string Service = "DesktopSystem";
            Register(Runtime, Service, "Text", "(Self: DesktopSystem, Key: string) -> string", SystemText);
            Register(Runtime, Service, "Action", "(Self: DesktopSystem, Role: string, Open: boolean) -> number", SystemAction);
            Register(Runtime, Service, "Modifiers", "(Self: DesktopSystem) -> number", SystemModifiers);
            Register(Runtime, Service, "WatchLauncher",
                "(Self: DesktopSystem, Owner: string, Enabled: boolean) -> number", WatchLauncher);
            if (Lui_RegisterHostSignal(Runtime, Service, "LauncherChanged", "Signal<number, number>") != 1 ||
                Lui_RegisterHostSignal(Runtime, Service, "ClockChanged", "Signal") != 1 ||
                Lui_RegisterHostSignal(Runtime, Service, "StatusChanged", "Signal") != 1 ||
                Lui_RegisterHostSignal(Runtime, Service, "Wheel", "Signal<number, number, number, number>") != 1)
                throw new InvalidOperationException("[LUI:DesktopSystem] Signal registration failed");
            SystemEnabled = Granted;
            HasShell = Granted && FindWindow("Shell_TrayWnd", null) != 0;
        }

        public unsafe void Wheel(nint Runtime, int Window, double X, double Y, int Delta)
        {
            if (!SystemEnabled || Delta == 0 || !Windows.ContainsKey(Window)) return;
            Value* Args = stackalloc Value[4] { Result(Window), Result(X), Result(Y), Result(Delta) };
            Lui_EmitHostSignal(Runtime, "DesktopSystem", "Wheel", ref Args[0], 4);
        }

        private static string NetworkState()
        {
            try
            {
                var Profile = NetworkInformation.GetInternetConnectionProfile();
                if (Profile == null) return "Offline";
                var Level = Profile.GetNetworkConnectivityLevel();
                if (Level != NetworkConnectivityLevel.InternetAccess) return "Limited";
                if (Profile.IsWlanConnectionProfile) return "WiFi" + (Profile.GetSignalBars() ?? 3);
                return Profile.IsWwanConnectionProfile ? "Mobile" : "Wired";
            }
            catch (Exception) { return ""; }
        }

        private void ConnectivityChanged(object Sender) => Interlocked.Exchange(ref NetworkDirty, 1);

        public void StopSystem()
        {
            SystemEnabled = false;
            if (Listening)
            {
                try { NetworkInformation.NetworkStatusChanged -= ConnectivityChanged; }
                catch (Exception) { }
                Listening = false;
            }
        }

        private static string BatteryState()
        {
            if (!GetSystemPowerStatus(out var Reading) || Reading.Flags == 255 ||
                (Reading.Flags & 128) != 0 || Reading.Percentage > 100) return "";
            return (Reading.AC == 1 ? "+" : "") + Reading.Percentage;
        }

        public void PumpSystem(nint Runtime)
        {
            if (!SystemEnabled) return;
            PumpLauncherVisibility(Runtime);
            Value Empty = default;
            if (ClockRequested)
            {
                long Stamp = DateTime.Now.Ticks / (SecondsRequested ? TimeSpan.TicksPerSecond : TimeSpan.TicksPerMinute);
                if (LastClock != Stamp) { LastClock = Stamp; ClockPending = true; }
                if (ClockPending)
                    ClockPending = Lui_EmitHostSignal(Runtime, "DesktopSystem", "ClockChanged", ref Empty, 0) != 1;
            }
            if (!StatusRequested || !HasShell) return;
            long Now = Environment.TickCount64;
            if (SoundJob is { IsCompleted: true })
            {
                if (SoundJob.IsCompletedSuccessfully && Volume != SoundJob.Result)
                { Volume = SoundJob.Result; StatusPending = true; }
                SoundJob = null;
            }
            if (SoundJob == null && Now >= NextSound)
            {
                NextSound = Now + 2500;
                SoundJob = Task.Run(VolumeState);
            }
            if (NetworkJob is { IsCompleted: true })
            {
                if (NetworkJob.IsCompletedSuccessfully && Network != NetworkJob.Result)
                { Network = NetworkJob.Result; StatusPending = true; }
                NetworkJob = null;
            }
            if (NetworkJob == null && (Now >= NextNetwork || Volatile.Read(ref NetworkDirty) != 0))
            {
                if (NextNetwork == 0)
                {
                    try { NetworkInformation.NetworkStatusChanged += ConnectivityChanged; Listening = true; }
                    catch (Exception) { }
                }
                Interlocked.Exchange(ref NetworkDirty, 0);
                NextNetwork = Now + 30000;
                NetworkJob = Task.Run(NetworkState);
                var Battery = BatteryState();
                if (Power != Battery) { Power = Battery; StatusPending = true; }
            }
            if (StatusPending)
                StatusPending = Lui_EmitHostSignal(Runtime, "DesktopSystem", "StatusChanged", ref Empty, 0) != 1;
        }

        private int SystemText(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = ReplyBytes([]);
            if (Count != 1 || Argument(Args, 0).Type != 3) return 0;
            var Raw = Argument(Args, 0);
            if (!SystemEnabled || Raw.Text == 0 || Raw.TextLength is 0 or > 32) return 1;
            string? Key = Marshal.PtrToStringUTF8(Raw.Text, (int)Raw.TextLength);
            if (Key is "Time" or "TimeSeconds" or "ShortTime" or "ShortTimeSeconds")
            {
                ClockRequested = true;
                SecondsRequested = Key.EndsWith("Seconds", StringComparison.Ordinal);
            }
            else if (Key is "Volume" or "Network" or "Battery") StatusRequested = true;
            var Now = DateTime.Now;
            var Culture = CultureInfo.CurrentCulture;
            var Format = Culture.DateTimeFormat;
            string Data = Key switch
            {
                "Time" => Now.ToString("t", Culture),
                "TimeSeconds" => Now.ToString("T", Culture),
                "ShortTime" => Now.ToString(Format.ShortTimePattern.Replace("tt","").Trim(), Culture),
                "ShortTimeSeconds" => Now.ToString(Format.LongTimePattern.Replace("tt","").Trim(), Culture),
                "Date" => Now.ToString("d", Culture),
                "ShortDate" => Now.ToString(Format.ShortDatePattern.IndexOf('d') < Format.ShortDatePattern.IndexOf('M') ?
                    "d/M" : "M/d", Culture),
                "LongDate" => Now.ToString("D", Culture),
                "Volume" => Volume,
                "Network" => Network,
                "Battery" => Power,
                "Shell" => HasShell ? "Windows" : "",
                _ => ""
            };
            Output = ReplyBytes(Encoding.UTF8.GetBytes(Data));
            return 1;
        }

        private static bool Held(int Key) => (GetAsyncKeyState(Key) & 0x8000) != 0;

        private int SystemModifiers(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result(!SystemEnabled || ForegroundId() == 0 ? 0 :
                (Held(17) ? 1 : 0) | (Held(16) ? 2 : 0) | (Held(18) ? 4 : 0));
            return 1;
        }

        private static bool Shortcut(ushort Modifier, ushort Key)
        {
            if (Held(16) || Held(17) || Held(18) || Held(0x5B) || Held(0x5C) || Held(Key)) return false;
            static KeyInput Input(ushort Code, bool Release) => new() {
                Type = 1, Key = Code, Flags = (uint)((Release ? 2 : 0) | (Code >= 0x5B ? 1 : 0))
            };
            KeyInput[] Events = Modifier == 0 ? [Input(Key, false), Input(Key, true)] :
                [Input(Modifier, false), Input(Key, false), Input(Key, true), Input(Modifier, true)];
            int Sent = (int)SendInput((uint)Events.Length, Events, Marshal.SizeOf<KeyInput>());
            if (Sent == Events.Length) return true;
            if (Sent > 0)
            {
                if (Modifier == 0 || Sent == 2) SendInput(1, [Input(Key, true)], Marshal.SizeOf<KeyInput>());
                if (Modifier != 0) SendInput(1, [Input(Modifier, true)], Marshal.SizeOf<KeyInput>());
            }
            return false;
        }

        private bool OverOwnedSurface()
        {
            if (!GetCursorPos(out var Cursor)) return false;
            var Root = GetAncestor(WindowFromPoint(Cursor), 2);
            return Root != 0 && Windows.Values.Any(Entry => Entry.Target is { IsAlive:true, Visible:true } Window
                && Window.Handle == Root);
        }

        private int SystemAction(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || Argument(Args, 0).Type != 3 || Argument(Args, 1).Type != 1) return 0;
            var Raw = Argument(Args, 0);
            if (!SystemEnabled || !HasShell || Raw.Text == 0 || Raw.TextLength is 0 or > 32) return 1;
            string? Role = Marshal.PtrToStringUTF8(Raw.Text, (int)Raw.TextLength);
            bool Open = Argument(Args, 1).Boolean != 0;
            var Settings = Role switch
            {
                "DateSettings" => "ms-settings:dateandtime",
                "SoundSettings" => "ms-settings:sound",
                "VolumeMixer" => "ms-settings:apps-volume",
                "NetworkSettings" => "ms-settings:network-status",
                "BluetoothSettings" => "ms-settings:bluetooth",
                "BatterySettings" => "ms-settings:powersleep",
                "NotificationSettings" => "ms-settings:notifications",
                "Personalization" => "ms-settings:personalization",
                "ApplicationSettings" => "ms-settings:appsfeatures",
                _ => null
            };
            bool Audio = Role is "VolumeUp" or "VolumeDown" or "Mute";
            if (!Audio && Settings == null && Role is not ("Start" or "QuickLink" or "Search" or "TaskView" or
                "Widgets" or "QuickSettings" or "Notifications" or "Desktop" or "FileManager")) return 1;
            if (!Open) { Output = Result(1); return 1; }
            // Confine shortcut dispatch to an interaction with a caller-owned
            // surface. Wheel events may be routed over an inactive window.
            if (ForegroundId() == 0 && !(Audio && OverOwnedSurface())) return 1;
            try
            {
                if (Settings != null)
                {
                    var File = Marshal.StringToCoTaskMemUni(Settings);
                    try
                    {
                        var Data = new ExecuteInfo { Size = (uint)Marshal.SizeOf<ExecuteInfo>(),
                            File = File, Mask = 0x400, Show = 1 };
                        if (ShellExecuteExW(ref Data)) Output = Result(1);
                    }
                    finally { Marshal.FreeCoTaskMem(File); }
                    return 1;
                }
                const ushort LeftWin = 0x5B;
                bool Accepted = Role switch {
                    "Start" => Shortcut(17, 27),
                    "QuickLink" => Shortcut(LeftWin, 'X'),
                    "Search" => Shortcut(LeftWin, 'S'),
                    "TaskView" => Shortcut(LeftWin, 9),
                    "Widgets" => Shortcut(LeftWin, 'W'),
                    "QuickSettings" => Shortcut(LeftWin, 'A'),
                    "Notifications" => Shortcut(LeftWin, 'N'),
                    "Desktop" => Shortcut(LeftWin, 'D'),
                    "FileManager" => Shortcut(LeftWin, 'E'),
                    "VolumeUp" => Shortcut(0, 0xAF),
                    "VolumeDown" => Shortcut(0, 0xAE),
                    "Mute" => Shortcut(0, 0xAD),
                    _ => false
                };
                if (Audio && Accepted) NextSound = Environment.TickCount64 + 90;
                Output = Result(Accepted ? 1 : 0);
            }
            catch (Exception) { Output = Result(); }
            return 1;
        }

        // Keep endpoint activation and RPC off the dispatcher. Nothing is
        // recorded. Only the default render device's level and mute bit are read.
        [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IMMDeviceEnumerator
        {
            [PreserveSig] int EnumAudioEndpoints(int Flow, uint Mask, out nint Devices);
            [PreserveSig] int GetDefaultAudioEndpoint(int Flow, int Role, out IMMDevice Device);
        }

        [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IMMDevice
        {
            [PreserveSig] int Activate(ref Guid Id, uint Context, nint Arguments, out IAudioEndpointVolume Endpoint);
        }

        [ComImport, Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IAudioEndpointVolume
        {
            [PreserveSig] int RegisterControlChangeNotify(nint Notify);
            [PreserveSig] int UnregisterControlChangeNotify(nint Notify);
            [PreserveSig] int GetChannelCount(out uint Count);
            [PreserveSig] int SetMasterVolumeLevel(float Level, nint EventContext);
            [PreserveSig] int SetMasterVolumeLevelScalar(float Level, nint EventContext);
            [PreserveSig] int GetMasterVolumeLevel(out float Level);
            [PreserveSig] int GetMasterVolumeLevelScalar(out float Level);
            [PreserveSig] int SetChannelVolumeLevel(uint Index, float Level, nint EventContext);
            [PreserveSig] int SetChannelVolumeLevelScalar(uint Index, float Level, nint EventContext);
            [PreserveSig] int GetChannelVolumeLevel(uint Index, out float Level);
            [PreserveSig] int GetChannelVolumeLevelScalar(uint Index, out float Level);
            [PreserveSig] int SetMute(int Muted, nint EventContext);
            [PreserveSig] int GetMute(out int Muted);
        }

        private static string VolumeState()
        {
            IMMDeviceEnumerator? Enumerator = null;
            IMMDevice? Device = null;
            IAudioEndpointVolume? Endpoint = null;
            try
            {
                var Class = Type.GetTypeFromCLSID(new("BCDE0395-E52F-467C-8E3D-C4579291692E"));
                if (Class == null) return "";
                Enumerator = Activator.CreateInstance(Class) as IMMDeviceEnumerator;
                Guid Id = typeof(IAudioEndpointVolume).GUID;
                if (Enumerator == null || Enumerator.GetDefaultAudioEndpoint(0, 0, out Device) < 0 ||
                    Device.Activate(ref Id, 23, 0, out Endpoint) < 0 ||
                    Endpoint.GetMasterVolumeLevelScalar(out var Level) < 0 || Endpoint.GetMute(out int Muted) < 0)
                    return "";
                return (Muted != 0 ? "Muted " : "") + Math.Clamp((int)Math.Round(Level * 100), 0, 100);
            }
            catch (Exception) { return ""; }
            finally
            {
                if (Endpoint != null) Marshal.ReleaseComObject(Endpoint);
                if (Device != null) Marshal.ReleaseComObject(Device);
                if (Enumerator != null) Marshal.ReleaseComObject(Enumerator);
            }
        }
    }
}
