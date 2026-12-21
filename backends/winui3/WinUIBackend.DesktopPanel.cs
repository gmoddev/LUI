using System.Runtime.InteropServices;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    // A reservation is attached to one runtime-owned top-level window. The
    // Shell owns the work area. Never write SPI_SETWORKAREA or taskbar state.
    protected sealed partial class DesktopMetrics
    {
        public bool PanelEnabled => PanelCallback != null;
        private const uint AbmNew = 0, AbmRemove = 1, AbmQueryPos = 2, AbmSetPos = 3,
            AbmActivate = 6, AbmWindowPosChanged = 9;
        private const uint AbnStateChange = 0, AbnPosChanged = 1, AbnFullScreenApp = 2;
        private const uint WmDestroy = 2, WmActivate = 6, WmWindowPosChanged = 0x47,
            WmDisplayChange = 0x7E, WmDpiChanged = 0x2E0;

        private const uint WmSetCursor = 0x20, WmNcMouseMove = 0xA0, WmMouseMove = 0x200, WmPointerEnter = 0x249;

        private delegate nint PanelProcedure(nint Window, uint Message, nuint WParam, nint LParam, nuint Id, nuint Data);
        [DllImport("comctl32", ExactSpelling = true)]
        private static extern bool SetWindowSubclass(nint Window, PanelProcedure Procedure, nuint Id, nuint Data);
        [DllImport("comctl32", ExactSpelling = true)]
        private static extern bool RemoveWindowSubclass(nint Window, PanelProcedure Procedure, nuint Id);
        [DllImport("comctl32", ExactSpelling = true)]
        private static extern nint DefSubclassProc(nint Window, uint Message, nuint WParam, nint LParam);
        [DllImport("user32", CharSet = CharSet.Unicode)]
        private static extern uint RegisterWindowMessage(string Name);
        [DllImport("user32", CharSet = CharSet.Unicode)]
        private static extern nint FindWindow(string Class, string? Name);

        private sealed class Panel(nint Handle)
        {
            public readonly nint Window = Handle;
            public int Monitor, Edge, Thickness;
            public bool AvoidAutoHide, Registered, Reflow, Moved, Activated, Restart;
            public bool? FullScreen, Over;
            public int RevealPixels;
            public bool Exposed = true, Clipped, FullscreenActive;
            public bool FollowLauncher, WithLauncher;
            public bool? LauncherNotice;
            public nint Display;
            public long CheckBandAt;
            public bool LowerBand, PointerInBand;
            public Rect Slot, Frame;
        }

        private readonly Dictionary<int, Panel> Panels = new();
        private PanelProcedure? PanelCallback;
        private uint PanelMessage, TaskbarCreated;

        public void RegisterPanels(nint Runtime, bool AllowNative)
        {
            Register(Runtime, "DesktopPanel", "Reserve",
                "(Self: DesktopPanel, Name: string, Monitor: number, Edge: string, Thickness: number, AvoidAutoHide: boolean) -> number", ReservePanel);
            Register(Runtime, "DesktopPanel", "Release", "(Self: DesktopPanel, Name: string) -> number", ReleasePanel);
            if (!AllowNative) return;
            PanelMessage = RegisterWindowMessage("LUI.DesktopPanel.AppBar.v1");
            TaskbarCreated = RegisterWindowMessage("TaskbarCreated");
            if (PanelMessage != 0 && TaskbarCreated != 0) PanelCallback = PanelEvent;
        }

        private nint PanelEvent(nint Window, uint Message, nuint WParam, nint LParam, nuint Id, nuint Data)
        {
            // Explorer sends notifications synchronously during negotiation.
            // Queue work on the host pump, outside the subclass and Luau stack.
            if (Panels.TryGetValue((int)Id, out var Bar) && Bar.Window == Window)
            {
                if (Message == WmDestroy) RemovePanel((int)Id);
                else if (Message is WmSetCursor or WmMouseMove or WmNcMouseMove or WmPointerEnter)
                {
                    // The retracted two-pixel strip can be over a child HWND or
                    // a non-client frame. Don't wait for a toolkit click or the
                    // idle timer. The owner samples the real cursor after dispatch.
                    if (Bar.Registered && Bar.RevealPixels > 0 && !Bar.Exposed) RequestEdgePump();
                }
                else if (Message == TaskbarCreated)
                {
                    Bar.Restart = PreferencesPending = true;
                    if (ApplicationAccess) ReloadAt = Environment.TickCount64 + 1200;
                }
                else if (Message is 0x1A or 0x31A or 0x320) PreferencesPending = true; // settings, theme, color
                else if (Message == PanelMessage)
                {
                    if (WParam is AbnPosChanged or AbnStateChange) Bar.Reflow = true;
                    else if (WParam == AbnFullScreenApp) Bar.FullScreen = Bar.FullscreenActive = LParam != 0;
                }
                else if (Message is WmDisplayChange or WmDpiChanged) Bar.Reflow = PreferencesPending = true;
                else if (Message == WmWindowPosChanged) Bar.Moved = true;
                else if (Message == WmActivate) Bar.Activated = true;
            }
            return DefSubclassProc(Window, Message, WParam, LParam);
        }

        private static AppBarData Request(Panel Bar) => new()
        {
            Size = (uint)Marshal.SizeOf<AppBarData>(), Window = Bar.Window, Edge = (uint)Bar.Edge
        };

        private static void Unregister(Panel Bar)
        {
            if (!Bar.Registered) return;
            Bar.Registered = false;
            Bar.Slot = Bar.Frame = default;
            var Data = Request(Bar);
            SHAppBarMessage(AbmRemove, ref Data);
        }

        public void RemovePanel(int Id)
        {
            if (!Panels.Remove(Id, out var Bar)) return;
            if (Bar.WithLauncher || Bar.LowerBand) SetLauncherOrder(Bar, false);
            if (Bar.Clipped) SetWindowRgn(Bar.Window, 0, false);
            RemoveShellPanel(Id);
            RemoveWindowSubclass(Bar.Window, PanelCallback!, (nuint)Id);
            Unregister(Bar);
        }

        public void StopPanels()
        {
            foreach (int Id in Panels.Keys.ToArray()) RemovePanel(Id);
        }

        private static bool Same(Rect A, Rect B) =>
            A.Left == B.Left && A.Top == B.Top && A.Right == B.Right && A.Bottom == B.Bottom;

        private static bool PositionPanel(Panel Bar)
        {
            Rect Frame = Bar.Frame;
            if (GetWindowRect(Bar.Window, out var Current) && Same(Current, Frame)) return true;
            const uint Flags = 0x10 | 0x04 | 0x200; // NOACTIVATE | NOZORDER | NOOWNERZORDER
            return SetWindowPos(Bar.Window, 0, Frame.Left, Frame.Top,
                Frame.Right - Frame.Left, Frame.Bottom - Frame.Top, Flags);
        }

        private bool Negotiate(Panel Bar)
        {
            Bar.Reflow = false;
            nint Monitor = DisplayFor(Bar.Window, Bar.Monitor, out _);
            var Info = new MonitorInfo { Size = Marshal.SizeOf<MonitorInfo>() };
            if (Monitor == 0 || !GetMonitorInfo(Monitor, ref Info) || FindWindow("Shell_TrayWnd", null) == 0) return false;
            int Depth = (int)Math.Round(Bar.Thickness * DisplayScale(Monitor, Bar.Window), MidpointRounding.AwayFromZero);
            Rect Screen = Info.Monitor;
            bool Vertical = Bar.Edge is 0 or 2;
            int Extent = Vertical ? Screen.Right - Screen.Left : Screen.Bottom - Screen.Top;
            if (Depth < 1 || Depth >= Extent || Bar.RevealPixels >= Depth) return false;
            // Keep a slim permanent hit target. Revealing a panel must never
            // resize every maximized window or steal the shell's auto-hide slot.
            int FullDepth = Depth;
            if (Bar.RevealPixels > 0) Depth = Bar.RevealPixels;
            var Data = Request(Bar);
            if (!Bar.Registered)
            {
                Data.Callback = PanelMessage;
                if (SHAppBarMessage(AbmNew, ref Data) == 0) return false;
                Bar.Registered = true;
            }

            // Always start at the monitor edge. rcWork already excludes our
            // previous slot, so using it here would stack our own reservation.
            Data.Bounds = Screen;
            if (SHAppBarMessage(AbmQueryPos, ref Data) == 0) return false;
            int Reveal = Bar.AvoidAutoHide ? AutoHideDepth(Info, Bar.Edge) : 0;
            if (Reveal >= Extent - Depth) return false;
            ref Rect Slot = ref Data.Bounds;
            switch (Bar.Edge)
            {
                case 0: Slot.Right = Math.Max(Slot.Left, Screen.Left + Reveal) + Depth; break;
                case 1: Slot.Bottom = Math.Max(Slot.Top, Screen.Top + Reveal) + Depth; break;
                case 2: Slot.Left = Math.Min(Slot.Right, Screen.Right - Reveal) - Depth; break;
                case 3: Slot.Top = Math.Min(Slot.Bottom, Screen.Bottom - Reveal) - Depth; break;
            }
            if (Slot.Left < Screen.Left || Slot.Top < Screen.Top || Slot.Right > Screen.Right ||
                Slot.Bottom > Screen.Bottom || Slot.Right <= Slot.Left || Slot.Bottom <= Slot.Top) return false;
            // Explorer can notify us about our own SETPOS. A matching query
            // must converge without another work-area broadcast.
            if (!Same(Slot, Bar.Slot) && SHAppBarMessage(AbmSetPos, ref Data) == 0) return false;
            if (Slot.Right - Slot.Left < (Vertical ? Depth : 1) ||
                Slot.Bottom - Slot.Top < (Vertical ? 1 : Depth)) return false;
            Bar.Slot = Slot;
            Bar.Display = Monitor;

            // Leave any reveal band outside the interactive HWND, so an
            // auto-hidden bar can still appear underneath the panel.
            Rect Frame = Slot;
            switch (Bar.Edge)
            {
                case 0: Frame.Left = Frame.Right - Depth; break;
                case 1: Frame.Top = Frame.Bottom - Depth; break;
                case 2: Frame.Right = Frame.Left + Depth; break;
                case 3: Frame.Bottom = Frame.Top + Depth; break;
            }
            if (Bar.RevealPixels > 0)
            {
                int Delta = FullDepth - Depth;
                switch (Bar.Edge)
                {
                    case 0: if (Bar.Exposed) Frame.Right += Delta; else Frame.Left -= Delta; break;
                    case 1: if (Bar.Exposed) Frame.Bottom += Delta; else Frame.Top -= Delta; break;
                    case 2: if (Bar.Exposed) Frame.Left -= Delta; else Frame.Right += Delta; break;
                    case 3: if (Bar.Exposed) Frame.Top -= Delta; else Frame.Bottom += Delta; break;
                }
            }
            if (!ClipToMonitor(Bar, Frame, Screen)) return false;
            bool Changed = !Same(Frame, Bar.Frame);
            Bar.Frame = Frame;
            if (!PositionPanel(Bar)) return false;
            if (Changed)
            {
                Bar.CheckBandAt = 0;
                Interlocked.Exchange(ref DisplayPending, 1);
            }
            return true;
        }

        public void PumpPanels()
        {
            if (Panels.Count == 0) return;
            foreach (var Bar in Panels.Values)
            {
                if (Bar.Restart)
                {
                    // Explorer lost its registration table.
                    Bar.Restart = false;
                    Unregister(Bar);
                    Bar.Reflow = true;
                }
                if (Bar.Reflow && !Negotiate(Bar))
                {
                    Unregister(Bar);
                    Interlocked.Exchange(ref DisplayPending, 1);
                }
                if (!Bar.Registered) continue;
                if (Bar.FullScreen is bool Full)
                {
                    Bar.FullScreen = null;
                    Bar.CheckBandAt = 0;
                    const uint Flags = 0x10 | 0x02 | 0x01 | 0x200; // NOACTIVATE | NOMOVE | NOSIZE | NOOWNERZORDER
                    if (Bar.WithLauncher) SetLauncherOrder(Bar, true);
                    else SetWindowPos(Bar.Window, Full ? 1 : 0, 0, 0, 0, 0, Flags); // HWND_BOTTOM / HWND_TOP
                }
                if (Bar.Moved)
                {
                    Bar.Moved = false;
                    if (!IsIconic(Bar.Window)) PositionPanel(Bar);
                    var Data = Request(Bar);
                    SHAppBarMessage(AbmWindowPosChanged, ref Data);
                }
                if (Bar.Activated)
                {
                    Bar.Activated = false;
                    var Data = Request(Bar);
                    SHAppBarMessage(AbmActivate, ref Data);
                }
            }
        }

        private int ReservePanel(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 5 || !Integer(Args, 1, out int Monitor) || Monitor < 0 ||
                !Integer(Args, 3, out int Thickness) || Thickness < 1 || Argument(Args, 4).Type != 1) return 0;
            var Side = Argument(Args, 2);
            if (Side.Type != 3 || Side.Text == 0 || Side.TextLength is 0 or > 6) return 0;
            int Edge = Marshal.PtrToStringUTF8(Side.Text, (int)Side.TextLength) switch
            {
                "Left" => 0, "Top" => 1, "Right" => 2, "Bottom" => 3, _ => -1
            };
            if (Edge < 0) return 0;
            if (PanelCallback == null) return 1;
            var (Id, Target) = Find(Args);
            if (Target is not { } Window || OwnedHandles.ContainsKey(Id)) return 1;
            nint Handle = Window.Handle;
            if (Handle == 0 || IsIconic(Handle)) return 1;
            if (!Panels.TryGetValue(Id, out var Bar))
            {
                if (!SetWindowSubclass(Handle, PanelCallback, (nuint)Id, 0)) return 1;
                Bar = new Panel(Handle);
                Panels.Add(Id, Bar);
            }
            if (Bar.Monitor != Monitor || Bar.Edge != Edge) Unregister(Bar);
            Bar.Monitor = Monitor;
            Bar.Edge = Edge;
            Bar.Thickness = Thickness;
            Bar.AvoidAutoHide = Argument(Args, 4).Boolean != 0;
            if (Negotiate(Bar)) Output = Result(1);
            else Unregister(Bar);
            return 1;
        }

        private int ReleasePanel(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 1) return 0;
            var (Id, Target) = Find(Args);
            if (Target != null && Panels.ContainsKey(Id))
            {
                RemovePanel(Id);
                Output = Result(1);
            }
            return 1;
        }
    }
}
