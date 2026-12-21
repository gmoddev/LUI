using System.Runtime.InteropServices;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    // Trusted desktop hosts opt in after granting HostServices. Only windows owned by this runtime resolve.
    protected DesktopMetrics? WindowMetrics;

    internal void StartWindowMetrics()
    {
        (WindowMetrics ??= new DesktopMetrics()).RegisterMetrics(Runtime);
    }

    internal void StartDesktopPlacement()
    {
        (WindowMetrics ??= new DesktopMetrics()).RegisterPlacement(Runtime);
    }

    protected sealed partial class DesktopMetrics
    {
        [StructLayout(LayoutKind.Sequential)]
        private struct Value
        {
            public uint Size, Type;
            public double Number;
            public nint Text;
            public ulong TextLength;
            public int Boolean;
            public uint Reserved;
        }

        [StructLayout(LayoutKind.Sequential)] private struct Point { public int X, Y; }
        [StructLayout(LayoutKind.Sequential)] private struct Rect { public int Left, Top, Right, Bottom; }
        [StructLayout(LayoutKind.Sequential)] private struct MonitorInfo { public int Size; public Rect Monitor, Work; public int Flags; }
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        private delegate int Method(nint Context, nint Args, uint Count, out Value Result);
        [DllImport("LuiRuntime", CallingConvention=CallingConvention.Cdecl)]
        private static extern int Lui_RegisterHostMethod(nint Runtime, string Service, string Name, string Type, Method Callback, nint Context);
        [DllImport("user32")] private static extern bool ClientToScreen(nint Window, ref Point Position);
        [DllImport("user32")] private static extern bool GetClientRect(nint Window, out Rect Client);
        [DllImport("user32")] private static extern uint GetDpiForWindow(nint Window);
        [DllImport("user32")] private static extern nint WindowFromPoint(Point Position);
        [DllImport("user32")] private static extern nint GetAncestor(nint Window, uint Mode);
        [DllImport("user32")] private static extern bool IsIconic(nint Window);
        [DllImport("user32")] private static extern nint MonitorFromRect(ref Rect Area, uint Flags);
        [DllImport("user32", EntryPoint="GetMonitorInfoW")] private static extern bool GetMonitorInfo(nint Monitor, ref MonitorInfo Info);
        private readonly Dictionary<int, (string Name, DesktopView Target)> Windows = new();
        private readonly Dictionary<int, (nint Handle, nint Owner)> OwnedHandles = new();
        [DllImport("user32")] private static extern nint GetWindow(nint Handle, uint Which);
        [DllImport("user32", EntryPoint="SetWindowLongPtrW")] private static extern nint SetWindowLongPtr(nint Handle, int Index, nint Value);
        private readonly List<Method> Registered = new();

        private void Register(nint Runtime, string Service, string Name, string Signature, Method Call)
        {
            if (Lui_RegisterHostMethod(Runtime, Service, Name, Signature, Call, 0) == 0)
                throw new InvalidOperationException("[LUI:WindowMetrics] Registration failed: " + Name);
            Registered.Add(Call);
        }

        public void RegisterMetrics(nint Runtime)
        {
            const string Service = "DesktopWindowMetrics";
            Register(Runtime, Service, "Read", "(Self: DesktopWindowMetrics, Name: string, Field: number) -> number", Read);
            Register(Runtime, Service, "Place", "(Self: DesktopWindowMetrics, Name: string, X: number, Y: number, Width: number, Height: number) -> number", Place);
            Register(Runtime, Service, "Own", "(Self: DesktopWindowMetrics, Name: string, Owner: string) -> number", Own);
            Register(Runtime, Service, "At", "(Self: DesktopWindowMetrics, X: number, Y: number) -> number", At);
        }

        public void RegisterPlacement(nint Runtime)
        {
            Register(Runtime, "DesktopPlacement", "AlignBottom",
                "(Self: DesktopPlacement, Name: string, Width: number, Height: number, Gap: number) -> number", AlignBottom);
        }

        private int AlignBottom(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 4 || !Integer(Args, 1, out int Width) || !Integer(Args, 2, out int Height) ||
                !Integer(Args, 3, out int Gap) || Width is < 1 or > 8192 || Height is < 1 or > 8192 ||
                Gap is < 0 or > 128) return 0;
            try
            {
                if (Find(Args).Target is not { } Window) return 1;
                var Handle = Window.Handle;
                if (Handle == 0 || IsIconic(Handle)) return 1;
                var App = Window.Frame;
                var Bounds = new Rect { Left = App.X, Top = App.Y,
                    Right = App.X + App.Width, Bottom = App.Y + App.Height };
                var Info = new MonitorInfo { Size = Marshal.SizeOf<MonitorInfo>() };
                if (!GetMonitorInfo(MonitorFromRect(ref Bounds, 2), ref Info)) return 1;
                var Work = Info.Work;
                uint Dpi = GetDpiForWindow(Handle);
                double Scale = (Dpi == 0 ? 96 : Dpi) / 96.0;
                int W = Math.Min((int)Math.Round(Width * Scale), Work.Right - Work.Left);
                int H = Math.Min((int)Math.Round(Height * Scale), Work.Bottom - Work.Top);
                if (W < 1 || H < 1) return 1;
                int X = Work.Left + (Work.Right - Work.Left - W) / 2;
                int Y = Math.Max(Work.Top, Work.Bottom - H - (int)Math.Round(Gap * Scale));
                if (App.X != X || App.Y != Y || App.Width != W || App.Height != H)
                    Window.MoveAndResize(X, Y, W, H);
                Output = Result(1);
                return 1;
            }
            catch (Exception Error) when (Error is COMException or InvalidOperationException or ArgumentException) { return 1; }
        }

        public void Name(int Id, DesktopView Target, string Name)
        {
            if (Name.Length is > 0 and <= 128) Windows[Id] = (Name, Target);
            else Windows.Remove(Id);
        }
        public void Remove(int Id)
        {
            RemoveAttention(Id);
            RemoveDrag(Id);
            RemovePreviews(Id);
            RemovePanel(Id);
            Windows.Remove(Id);
            OwnedHandles.Remove(Id);
            OriginalFrames.Remove(Id);
        }

        public void ReleaseOwners()
        {
            // Win32 destroys owned HWNDs when their owner closes. Runtime disposal
            // closes each native window itself, in runtime instance order.
            foreach (var Entry in OwnedHandles.Values)
                if (GetWindow(Entry.Handle, 4) == Entry.Owner)
                    SetWindowLongPtr(Entry.Handle, -8, 0);
            OwnedHandles.Clear();
        }

        private static readonly int ValueSize = Marshal.SizeOf<Value>();
        // The runtime supplies a contiguous array of blittable LuiValueV1.
        // Callers check the argument count before decoding. Copy the fields
        // in place and never retain the borrowed text pointer past the call.
        private static unsafe Value Argument(nint Args, int Index) => ((Value*)Args)[Index];
        private static Value Result(double Number = 0) => new() { Size = (uint)ValueSize, Type = 2, Number = Number };

        private static bool Integer(nint Args, int Index, out int Number)
        {
            Value Raw = Argument(Args, Index);
            Number = 0;
            if (Raw.Type != 2 || !double.IsFinite(Raw.Number) || Math.Abs(Raw.Number) > 1_000_000) return false;
            Number = (int)Math.Round(Raw.Number);
            return true;
        }
        private unsafe (int Id, DesktopView? Target) Find(nint Args, int Index = 0)
        {
            Value Raw = Argument(Args, Index);
            if (Raw.Type != 3 || Raw.Text == 0 || Raw.TextLength is 0 or > 512) return default;
            // Name lookups dominate positioning and hit testing. UTF-8
            // needs at most one UTF-16 unit per input byte.
            var Bytes = new ReadOnlySpan<byte>((void*)Raw.Text, (int)Raw.TextLength);
            Span<char> Buffer = stackalloc char[Bytes.Length];
            var Name = Buffer[..System.Text.Encoding.UTF8.GetChars(Bytes, Buffer)];
            (int Id, DesktopView? Target) Match = default;
            foreach (var Entry in Windows)
            {
                var (Key, Target) = Entry.Value;
                if (!Name.SequenceEqual(Key.AsSpan()) || !Target.IsAlive || Target.NativeClosed || Target.Handle == 0) continue;
                if (Match.Target != null) return default;
                Match = (Entry.Key, Target);
            }
            return Match;
        }
        private int Read(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || !Integer(Args, 1, out int Field)) return 0;
            try
            {
                var (Id, Target) = Find(Args);
                if (Target is not {} Window) return 1;
                var Handle = Window.Handle;
                if (IsIconic(Handle)) return 1;
                var App = Window.Frame;
                Point Origin = default;
                Rect Client = default;
                if (Field is 6 or 7 && !ClientToScreen(Handle, ref Origin)) return 1;
                if (Field is 8 or 9 && !GetClientRect(Handle, out Client)) return 1;
                Output = Result(Field switch {
                    0 => Id, 1 => App.X, 2 => App.Y,
                    3 => App.Width, 4 => App.Height,
                    5 => Window.RasterScale ?? GetDpiForWindow(Handle) / 96.0,
                    6 => Origin.X, 7 => Origin.Y,
                    8 => Math.Max(0, App.Width - (Client.Right - Client.Left)),
                    9 => Math.Max(0, App.Height - (Client.Bottom - Client.Top)),
                    _ => 0
                });
                return 1;
            }
            catch (Exception Error) when (Error is COMException or InvalidOperationException) { return 1; }
        }
        private int Own(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2) return 0;
            try
            {
                var ChildEntry = Find(Args);
                if (ChildEntry.Target is not {} Child || Find(Args, 1).Target is not {} Owner) return 1;
                nint Handle = Child.Handle;
                nint Parent = Owner.Handle;
                if (Handle == 0 || Parent == 0) return 1;
                for (nint Current = Parent; Current != 0; Current = GetWindow(Current, 4))
                    if (Current == Handle) return 1;
                SetWindowLongPtr(Handle, -8, Parent);
                if (GetWindow(Handle, 4) == Parent)
                {
                    OwnedHandles[ChildEntry.Id] = (Handle, Parent);
                    Output = Result(1);
                }
                return 1;
            }
            catch (Exception Error) when (Error is COMException or InvalidOperationException) { return 1; }
        }
        private int At(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || !Integer(Args, 0, out int X) || !Integer(Args, 1, out int Y)) return 0;
            var Root = GetAncestor(WindowFromPoint(new Point { X = X, Y = Y }), 2);
            if (Root == 0) return 1;
            try
            {
                foreach (var Entry in Windows)
                    if (Entry.Value.Target is { IsAlive: true, NativeClosed: false } Window &&
                        Window.Handle == Root) { Output = Result(Entry.Key); break; }
                return 1;
            }
            catch (Exception Error) when (Error is COMException or InvalidOperationException) { return 1; }
        }
        private int Place(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 5 || !Integer(Args, 1, out int X) || !Integer(Args, 2, out int Y) ||
                !Integer(Args, 3, out int W) || !Integer(Args, 4, out int H) || W < 1 || H < 1) return 0;
            try
            {
                if (Find(Args).Target is not {} Window) return 1;
                var Requested = new Rect { Left=X, Top=Y, Right=X+W, Bottom=Y+H };
                var Info = new MonitorInfo { Size = Marshal.SizeOf<MonitorInfo>() };
                if (!GetMonitorInfo(MonitorFromRect(ref Requested, 2), ref Info)) return 1;
                Rect Area = Info.Work;
                W = Math.Min(W, Area.Right - Area.Left); H = Math.Min(H, Area.Bottom - Area.Top);
                if (W < 1 || H < 1) return 1;
                Window.MoveAndResize(Math.Clamp(X,Area.Left,Area.Right-W),
                    Math.Clamp(Y,Area.Top,Area.Bottom-H), W,H);
                Output = Result(1);
                return 1;
            }
            catch (Exception Error) when (Error is COMException or InvalidOperationException) { return 1; }
        }
    }
}
