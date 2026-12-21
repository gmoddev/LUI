using System.Runtime.InteropServices;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    // Optional policy for windows owned by this runtime. No external window,
    // global input hook, work-area reservation or shell setting is involved.
    protected sealed partial class DesktopMetrics
    {
        private const string Surfaces = "DesktopSurface";
        private bool SurfaceEnabled, ActivationPending;
        private int DisplayPending;

        [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
        private static extern int Lui_RegisterHostSignal(nint Runtime, string Service, string Name, string Type);
        [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
        private static extern int Lui_EmitHostSignal(nint Runtime, string Service, string Name, ref Value Argument, uint Count);
        [DllImport("user32")] private static extern nint GetForegroundWindow();
        [DllImport("user32", EntryPoint="GetWindowLongPtrW")] private static extern nint GetWindowLongPtr(nint Window, int Field);
        [DllImport("user32")] private static extern bool SetWindowPos(nint Window, nint After, int X, int Y, int Width, int Height, uint Flags);
        [DllImport("user32")] private static extern nint MonitorFromWindow(nint Window, uint Flags);
        [DllImport("user32")] private static extern bool GetWindowRect(nint Handle, out Rect Bounds);
        [DllImport("shell32", ExactSpelling = true)] private static extern nint SHAppBarMessage(uint Message, ref AppBarData Data);
        [DllImport("shcore")] private static extern int GetDpiForMonitor(nint Monitor, int Type, out uint X, out uint Y);
        [DllImport("user32")] private static extern bool EnumDisplayMonitors(nint Device, nint Clip, MonitorCallback Callback, nint Context);
        private delegate bool MonitorCallback(nint Monitor, nint Device, nint Rect, nint Context);

        [StructLayout(LayoutKind.Sequential)]
        private struct AppBarData
        {
            public uint Size;
            public nint Window;
            public uint Callback, Edge;
            public Rect Bounds;
            public nint Parameter;
        }

        // Query the depth that an auto-hide appbar can reveal inside rcWork.
        // The window origin moves during its animation. Only its thickness
        // and the existing edge reservation contribute to the inset.
        private static int AutoHideDepth(MonitorInfo Info, int Edge)
        {
            const uint GetAutoHideBarEx = 0x0B;
            var Data = new AppBarData { Size = (uint)Marshal.SizeOf<AppBarData>(), Edge = (uint)Edge, Bounds = Info.Monitor };
            var Bar = SHAppBarMessage(GetAutoHideBarEx, ref Data);
            if (Bar == 0 || !GetWindowRect(Bar, out var Bounds)) return 0;
            return Edge is 0 or 2 ? Bounds.Right - Bounds.Left : Bounds.Bottom - Bounds.Top;
        }

        private static int RevealInset(MonitorInfo Info, int Edge)
        {
            int Reserved = Edge switch
            {
                0 => Info.Work.Left - Info.Monitor.Left, 1 => Info.Work.Top - Info.Monitor.Top,
                2 => Info.Monitor.Right - Info.Work.Right, _ => Info.Monitor.Bottom - Info.Work.Bottom
            };
            return Math.Max(0, AutoHideDepth(Info, Edge) - Reserved);
        }

        public void RegisterSurfaces(nint Runtime)
        {
            Register(Runtime, Surfaces, "Configure",
                "(Self: DesktopSurface, Name: string, Borderless: boolean, InSwitchers: boolean, ActivateOnShow: boolean) -> number", ConfigureSurface);
            Register(Runtime, Surfaces, "WorkArea",
                "(Self: DesktopSurface, Name: string, Monitor: number, Field: number) -> number", WorkArea);
            Register(Runtime, Surfaces, "Activate", "(Self: DesktopSurface, Name: string) -> number", ActivateSurface);
            if (Lui_RegisterHostSignal(Runtime, Surfaces, "ActivationChanged", "Signal<number>") != 1 ||
                Lui_RegisterHostSignal(Runtime, Surfaces, "WorkAreaChanged", "Signal") != 1)
                throw new InvalidOperationException("[LUI:DesktopSurface] Signal registration failed");
            SurfaceEnabled = true;
            StartWatcher();
        }

        public void StopSurfaces()
        {
            SurfaceEnabled = false;
            StopWatcher();
        }

        partial void StartWatcher();
        partial void StopWatcher();
        public void DisplayChanged() => Interlocked.Exchange(ref DisplayPending, 1);

        [DllImport("user32")] private static extern nint GetActiveWindow();
        private int ActivationHint;
        public void ActivationChanged(int Entering = 0)
        {
            ActivationHint = Entering;
            ActivationPending = true;
        }

        private int ForegroundId()
        {
            nint Active = GetForegroundWindow();
            if (Active == 0) return 0;
            foreach (var Entry in Windows)
            {
                if (Entry.Value.Target is { IsAlive: true, NativeClosed: false } Window && Window.Handle == Active) return Entry.Key;
            }
            return 0;
        }

        // Coalesce focus transfers between an owner and a transient. Never
        // dispatch into Luau synchronously from a native activation callback.
        public void PumpSurfaces(nint Runtime, nint Inventory)
        {
            if (!SurfaceEnabled) return;
            Value Argument = default;
            if (Interlocked.Exchange(ref DisplayPending, 0) != 0)
            {
                if (Inventory != 0) Lui_WindowsInventoryDisplaysChanged(Inventory);
                if (Lui_EmitHostSignal(Runtime, Surfaces, "WorkAreaChanged", ref Argument, 0) != 1)
                    Interlocked.Exchange(ref DisplayPending, 1);
            }
            if (!ActivationPending) return;
            ActivationPending = false;
            int Active = ForegroundId();
            // Foreground can be temporarily null during a transfer or on a
            // non-input desktop. Report a native activation only if confirmed
            // on this GUI thread. Never use this hint to authorize Activate.
            if (Active == 0 && ActivationHint != 0 && GetForegroundWindow() == 0 &&
                Windows.TryGetValue(ActivationHint, out var Local) &&
                Local.Target is { IsAlive: true, Visible: true, NativeClosed: false } &&
                Local.Target.Handle == GetActiveWindow()) Active = ActivationHint;
            Argument = Result(Active);
            if (Lui_EmitHostSignal(Runtime, Surfaces, "ActivationChanged", ref Argument, 1) != 1)
                ActivationPending = true;
        }

        private readonly Dictionary<int, uint> OriginalFrames = new();
        private int ConfigureSurface(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 4 || Argument(Args, 1).Type != 1 || Argument(Args, 2).Type != 1 || Argument(Args, 3).Type != 1)
                return 0;
            try
            {
                var (Id, Target) = Find(Args);
                if (Target is not { Visible: false, CanConfigure: true }) return 1;
                // A fixed-size presenter can retain WS_DLGFRAME (three pixels
                // on each side). Set the complete frame atomically while hidden.
                // The native switcher styles also work on a shell-less desktop.
                const int Style = -16, Extended = -20;
                const uint OverlappedWindow = 0x00CF0000, Popup = 0x80000000;
                const uint FrameMask = OverlappedWindow | Popup;
                const uint AppWindow = 0x40000, ToolWindow = 0x80;
                const uint RefreshFrame = 0x20 | 0x10 | 0x04 | 0x02 | 0x01; // FRAMECHANGED, NOACTIVATE, NOZORDER, NOMOVE, NOSIZE
                nint Handle = Target.Handle;
                if (Handle == 0) return 1;
                uint Previous = (uint)GetWindowLongPtr(Handle, Style);
                uint ExPrevious = (uint)GetWindowLongPtr(Handle, Extended);
                OriginalFrames.TryAdd(Id, Previous & FrameMask);
                uint Frame = Argument(Args, 1).Boolean != 0 ? Popup : OriginalFrames[Id];
                uint Switchers = Argument(Args, 2).Boolean != 0 ? AppWindow : ToolWindow;
                uint Next = (Previous & ~FrameMask) | Frame;
                uint ExNext = (ExPrevious & ~(AppWindow | ToolWindow)) | Switchers;
                SetWindowLongPtr(Handle, Style, (nint)Next);
                SetWindowLongPtr(Handle, Extended, (nint)ExNext);
                if (!SetWindowPos(Handle, 0, 0, 0, 0, 0, RefreshFrame) ||
                    ((uint)GetWindowLongPtr(Handle, Style) & FrameMask) != Frame ||
                    ((uint)GetWindowLongPtr(Handle, Extended) & (AppWindow | ToolWindow)) != Switchers)
                {
                    SetWindowLongPtr(Handle, Style, (nint)Previous);
                    SetWindowLongPtr(Handle, Extended, (nint)ExPrevious);
                    SetWindowPos(Handle, 0, 0, 0, 0, 0, RefreshFrame);
                    return 1;
                }
                Target.ActivateOnShow = Argument(Args, 3).Boolean != 0;
                Output = Result(1);
                return 1;
            }
            catch (Exception Error) when (Error is COMException or InvalidOperationException or ArgumentException) { return 1; }
        }

        private int ActivateSurface(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 1) return 0;
            try
            {
                // Keyboard navigation can move focus within this app, never
                // take it from another application or unminimize the owner.
                if (ForegroundId() == 0 || Find(Args).Target is not { Visible: true } Window ||
                    IsIconic(Window.Handle)) return 1;
                Window.ActivateWindow();
                Output = Result(GetForegroundWindow() == Window.Handle ? 1 : 0);
                return 1;
            }
            catch (Exception Error) when (Error is COMException or InvalidOperationException) { return 1; }
        }

        private static nint DisplayFor(nint Handle, int Index, out int Count)
        {
            Count = 0;
            if (Index == 0) return MonitorFromWindow(Handle, 2);
            var Items = new List<(nint Handle, MonitorInfo Info)>();
            if (!EnumDisplayMonitors(0, 0, (Current, _, _, _) =>
            {
                var Entry = new MonitorInfo { Size = Marshal.SizeOf<MonitorInfo>() };
                if (GetMonitorInfo(Current, ref Entry)) Items.Add((Current, Entry));
                return true;
            }, 0)) return 0;
            Count = Items.Count;
            return Index > Count ? 0 : Items.OrderByDescending(Item => Item.Info.Flags & 1)
                .ThenBy(Item => Item.Info.Monitor.Left).ThenBy(Item => Item.Info.Monitor.Top)
                .ElementAt(Index - 1).Handle;
        }

        private static double DisplayScale(nint Monitor, nint Handle) =>
            GetDpiForMonitor(Monitor, 0, out uint Dpi, out _) == 0 ? Dpi / 96.0 : GetDpiForWindow(Handle) / 96.0;

        private int WorkArea(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 3 || !Integer(Args, 1, out int Index) || Index < 0 ||
                !Integer(Args, 2, out int Field) || Field is < 0 or > 9) return 0;
            try
            {
                if (Find(Args).Target is not { } Window) return 1;
                nint Handle = Window.Handle;
                nint Monitor = DisplayFor(Handle, Field == 0 ? 1 : Index, out int Displays);
                if (Field == 0) { Output = Result(Displays); return 1; }
                var Info = new MonitorInfo { Size = Marshal.SizeOf<MonitorInfo>() };
                if (Monitor == 0 || !GetMonitorInfo(Monitor, ref Info)) return 1;
                var Work = Info.Work;
                Output = Result(Field switch
                {
                    1 => Work.Left, 2 => Work.Top, 3 => Work.Right - Work.Left, 4 => Work.Bottom - Work.Top,
                    5 => DisplayScale(Monitor, Handle),
                    >= 6 and <= 9 => RevealInset(Info, Field - 6),
                    _ => 0
                });
                return 1;
            }
            catch (Exception Error) when (Error is COMException or InvalidOperationException or ArgumentException) { return 1; }
        }
    }
}
