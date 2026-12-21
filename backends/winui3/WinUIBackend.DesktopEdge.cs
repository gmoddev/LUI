using System.Runtime.InteropServices;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        [DllImport("gdi32")] private static extern nint CreateRectRgn(int Left, int Top, int Right, int Bottom);
        [DllImport("user32")] private static extern int SetWindowRgn(nint Window, nint Region, bool Paint);
        [DllImport("user32")] private static extern bool IsZoomed(nint Window);
        [DllImport("dwmapi", EntryPoint = "DwmGetWindowAttribute")]
        private static extern int ReadFrameBounds(nint Window, int Attribute, out Rect Frame, int Size);
        private bool EdgeAccess;
        private nint LastEdgeForeground;
        private bool LastEdgeMaximized;

        private Action? EdgeWake;
        private bool EdgePosted;

        private void RequestEdgePump()
        {
            if (EdgeWake == null || EdgePosted) return;
            EdgePosted = true;
            EdgeWake();
        }

        public void RegisterEdge(nint Runtime, bool Granted, Action Wake)
        {
            Register(Runtime, "DesktopEdge", "Configure",
                "(Self: DesktopEdge, Owner: string, Pixels: number, Exposed: boolean) -> number", ConfigureEdge);
            Register(Runtime, "DesktopEdge", "Pointer", "(Self: DesktopEdge, Owner: string) -> number", EdgePointer);
            if (Lui_RegisterHostSignal(Runtime, "DesktopEdge", "Changed", "Signal<number, number>") != 1)
                throw new InvalidOperationException("[LUI:DesktopEdge] Signal registration failed");
            EdgeAccess = Granted;
            EdgeWake = Granted ? Wake : null;
        }

        private static bool ContainsPoint(Rect R, Point P) =>
            P.X >= R.Left && P.X < R.Right && P.Y >= R.Top && P.Y < R.Bottom;

        private static bool InRevealBand(Panel Bar, Point At) =>
            Bar.Registered && Bar.RevealPixels > 0 && ContainsPoint(Bar.Slot, At) && ContainsPoint(Bar.Frame, At);

        // A maximized or snapped window may extend beyond its *visible*
        // DWM frame. Allow only a verified invisible border at this particular
        // pixel. Keep visible content, fullscreen and topmost overlays in place.
        private static bool InvisibleBorder(Panel Bar, nint Hit, Point At)
        {
            if (Bar.FullscreenActive || Bar.WithLauncher || Hit == 0 || !InRevealBand(Bar, At)) return false;
            nint Cover = GetAncestor(Hit, 2); // GA_ROOT, distinct from the popup owner
            const int ThickFrame = 0x00040000;
            if (Cover == 0 || Cover == Bar.Window || (GetWindowLongPtr(Cover, -20) & 8) != 0 ||
                (!IsZoomed(Cover) && (GetWindowLongPtr(Cover, -16) & ThickFrame) == 0) ||
                ReadFrameBounds(Cover, 9, out Rect Frame, Marshal.SizeOf<Rect>()) != 0 ||
                Frame.Left >= Frame.Right || Frame.Top >= Frame.Bottom) return false;
            return !ContainsPoint(Frame, At);
        }

        private static bool PointerOver(Panel Bar, Point At, nint Hit, out bool Border)
        {
            // GA_ROOTOWNER includes child controls and the owned flyout.
            Border = false;
            if (Hit != 0 && GetAncestor(Hit, 3) == Bar.Window) return true;
            return Border = InvisibleBorder(Bar, Hit, At);
        }

        private int EdgePointer(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result(-1);
            if (Count != 1) return 0;
            if (EdgeAccess && Panels.TryGetValue(Find(Args).Id, out var Bar))
                Output = Result(GetCursorPos(out Point At) && PointerOver(Bar, At, WindowFromPoint(At), out _) ? 1 : 0);
            return 1;
        }

        private static void RaiseBand(Panel Bar)
        {
            // A plain HWND_TOP can leave the foreground resize border ahead.
            // Return to the normal band immediately and never take activation.
            const uint Flags = 0x10 | 0x02 | 0x01 | 0x200; // NOACTIVATE | NOMOVE | NOSIZE | NOOWNERZORDER
            if (SetWindowPos(Bar.Window, -1, 0, 0, 0, 0, Flags))
                Bar.LowerBand = !SetWindowPos(Bar.Window, -2, 0, 0, 0, 0, Flags);
        }

        private static void CheckRevealBand(Panel Bar, long Now, bool InBand, bool Border)
        {
            if (Bar.CheckBandAt > Now || Bar.WithLauncher || Bar.FullscreenActive) return;
            if (InBand)
            {
                // A snapped window may cover a corner but leave the midpoint
                // clear. A new obstruction must also be handled when the
                // cursor moves sideways without ever exiting the strip.
                if (Border)
                {
                    Bar.CheckBandAt = Now + 300;
                    RaiseBand(Bar);
                }
                return;
            }
            if (Bar.Exposed) return;
            // Prime the band on foreground changes, then once after DWM settles.
            Bar.CheckBandAt = Bar.CheckBandAt == 0 ? Now + 300 : long.MaxValue;
            Rect Slot = Bar.Slot;
            Point Middle = new() { X = Slot.Left + (Slot.Right - Slot.Left) / 2, Y = Slot.Top + (Slot.Bottom - Slot.Top) / 2 };
            if (InvisibleBorder(Bar, WindowFromPoint(Middle), Middle)) RaiseBand(Bar);
        }

        public unsafe void PumpEdges(nint Runtime)
        {
            EdgePosted = false;
            if (!EdgeAccess || Panels.Count == 0) return;
            Point? Cursor = null;
            nint Hit = 0;
            long Now = Environment.TickCount64;
            nint Foreground = GetForegroundWindow();
            bool Maximized = Foreground != 0 && IsZoomed(Foreground);
            if (Foreground != LastEdgeForeground || Maximized != LastEdgeMaximized)
            {
                LastEdgeForeground = Foreground;
                LastEdgeMaximized = Maximized;
                foreach (var Current in Panels.Values) Current.CheckBandAt = 0;
            }
            Panel? Next = null;
            int Target = 0;
            bool Enter = false, More = false;
            foreach (var (Id, Bar) in Panels)
            {
                if (Bar.LowerBand && !Bar.WithLauncher && SetLauncherOrder(Bar, false)) Bar.LowerBand = false;
                if (!Bar.Registered || Bar.RevealPixels == 0) continue;
                if (Cursor == null && GetCursorPos(out Point Mouse))
                {
                    Cursor = Mouse;
                    Hit = WindowFromPoint(Mouse);
                }
                bool InBand = Cursor is Point P && InRevealBand(Bar, P);
                bool Border = false;
                bool Over = Cursor is Point At && PointerOver(Bar, At, Hit, out Border);
                if ((InBand && !Bar.PointerInBand) || (Border && Bar.CheckBandAt == long.MaxValue))
                    Bar.CheckBandAt = 0;
                Bar.PointerInBand = InBand;
                CheckRevealBand(Bar, Now, InBand, Border);
                if (Bar.Over == Over) continue;
                // Prioritize the newly entered monitor. A listener can remove
                // or reconfigure its panel, so dispatch only after enumeration.
                More |= Next != null;
                if (Next == null || Over) { Next = Bar; Target = Id; Enter = Over; }
            }
            if (Next == null) return;
            var Before = Next.Over;
            Next.Over = Enter;
            Value* Values = stackalloc Value[2] { Result(Target), Result(Enter ? 1 : 0) };
            if (Lui_EmitHostSignal(Runtime, "DesktopEdge", "Changed", ref Values[0], 2) != 1)
                Next.Over = Before;
            if (More) RequestEdgePump();
        }

        private static bool ClipToMonitor(Panel Bar, Rect Frame, Rect Screen)
        {
            bool Clip = Bar.RevealPixels > 0 && !Bar.Exposed;
            if (!Clip && !Bar.Clipped) return true;
            if (Clip && Bar.Clipped && Same(Frame, Bar.Frame)) return true;
            nint Region = 0;
            if (Clip)
            {
                Region = CreateRectRgn(Math.Max(0, Screen.Left - Frame.Left), Math.Max(0, Screen.Top - Frame.Top),
                    Math.Min(Screen.Right, Frame.Right) - Frame.Left, Math.Min(Screen.Bottom, Frame.Bottom) - Frame.Top);
                if (Region == 0) return false;
            }
            if (SetWindowRgn(Bar.Window, Region, true) == 0)
            {
                if (Region != 0) DeleteObject(Region);
                return false;
            }
            // On success Windows owns the region.
            Bar.Clipped = Clip;
            return true;
        }

        private int ConfigureEdge(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 3 || !Integer(Args, 1, out int Pixels) || Pixels is < 0 or > 16 ||
                Argument(Args, 2).Type != 1) return 0;
            if (!EdgeAccess || !Panels.TryGetValue(Find(Args).Id, out var Bar) || !Bar.Registered) return 1;
            bool Exposed = Pixels == 0 || Argument(Args, 2).Boolean != 0;
            if (Pixels == Bar.RevealPixels && Exposed == Bar.Exposed) { Output = Result(1); return 1; }
            int Before = Bar.RevealPixels;
            bool Previous = Bar.Exposed;
            Bar.RevealPixels = Pixels;
            Bar.Exposed = Exposed;
            if (Pixels != Before) Bar.Over = null;
            if (Negotiate(Bar))
            {
                if (!Exposed)
                {
                    // The consumer can retract between pump samples. A stale
                    // true latch would suppress the next enter until a click.
                    Bar.Over = false;
                    Bar.PointerInBand = false;
                    RequestEdgePump();
                }
                if (Exposed && Pixels > 0 && !Bar.FullscreenActive)
                    SetWindowPos(Bar.Window, 0, 0, 0, 0, 0, 0x10 | 0x01 | 0x02 | 0x200); // top, no activation
                Output = Result(1);
            }
            else
            {
                Bar.RevealPixels = Before;
                Bar.Exposed = Previous;
                if (!Negotiate(Bar)) Bar.Reflow = true;
            }
            return 1;
        }
    }
}
