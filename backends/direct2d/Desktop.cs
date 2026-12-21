using System.Runtime.InteropServices;
using Lui.Desktop;
using Lui.Project;

namespace Lui.Direct2D;

// The optional desktop adapter has no XAML, DispatcherQueue or Windows App SDK
// dependency. The renderer and all per-control state stay in the native DLL.
internal sealed class Desktop : WindowsDesktopHost, IDisposable
{
    private enum Notification { Created, Named, Showing, Hiding, Retiring, Activation, Displays, Deactivation }
    [StructLayout(LayoutKind.Sequential)]
    private struct Rect { public int Left, Top, Right, Bottom; }

    private sealed class Surface(nint Window) : DesktopView
    {
        public override nint Handle => Window;
        public override void ActivateWindow() => SetForegroundWindow(Handle);
        public override (int X, int Y, int Width, int Height) Frame
        {
            get
            {
                if (!GetWindowRect(Handle, out var Area)) throw new InvalidOperationException();
                return (Area.Left, Area.Top, Area.Right-Area.Left, Area.Bottom-Area.Top);
            }
        }
        public override void MoveAndResize(int X, int Y, int Width, int Height)
        {
            if (!SetWindowPos(Handle, 0, X, Y, Width, Height, 0x14)) // NOZORDER | NOACTIVATE
                throw new InvalidOperationException();
        }
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int SurfaceCallback(nint Context, int Id, nint Handle, Notification Reason, nint Name);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int PumpCallback(nint Context);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int WheelCallback(nint Context, int Id, double X, double Y, int Delta);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate void OutputCallback(nint Context, nint Level, nint Message);

    [StructLayout(LayoutKind.Sequential)]
    private struct Services
    {
        public uint StructSize, Version;
        public nint Context;
        public SurfaceCallback Surface;
        public PumpCallback Pump;
        public WheelCallback Wheel;
    }
    private Services Callbacks;
    private readonly OutputCallback Output = Log;
    private readonly Dictionary<int, Surface> Surfaces = new();
    private nint Renderer, Wake;
    private bool Stopping;

    private int Changed(nint Context, int Id, nint Handle, Notification Reason, nint Name)
    {
        try
        {
            if (Stopping) return 1;
            if (Reason == Notification.Created)
            {
                Surfaces.Add(Id, new Surface(Handle) { Visible = false });
                return 1;
            }
            if (Reason == Notification.Displays) { WindowMetrics?.DisplayChanged(); return 1; }
            if (Reason is Notification.Activation or Notification.Deactivation)
            {
                WindowMetrics?.ActivationChanged(Reason == Notification.Activation ? Id : 0);
                return 1;
            }
            if (!Surfaces.TryGetValue(Id, out var View) || View.Handle != Handle) return 0;
            switch (Reason)
            {
                case Notification.Named:
                    WindowMetrics?.Name(Id, View, Marshal.PtrToStringUTF8(Name) ?? "");
                    break;
                case Notification.Showing:
                    View.Visible = true;
                    return View.ActivateOnShow ? 1 : 2;
                case Notification.Hiding:
                    View.Visible = false;
                    WindowMetrics?.RemovePanel(Id);
                    break;
                case Notification.Retiring:
                    View.Visible = View.IsAlive = false;
                    View.NativeClosed = true;
                    WindowMetrics?.Remove(Id);
                    Surfaces.Remove(Id);
                    break;
            }
            return 1;
        }
        catch (Exception) { return 0; }
    }

    protected override void PostDesktopInventory()
    {
        var Window = Volatile.Read(ref Wake);
        if (Window != 0) Lui_Direct2DWake(Window);
    }

    private int Pump(nint Context)
    {
        try { PumpDesktopServices(); return 1; }
        catch (Exception) { return 0; }
    }

    private int Wheel(nint Context, int Id, double X, double Y, int Delta)
    {
        if (WindowMetrics?.HasDesktopWheel != true) return 0;
        try { WindowMetrics.Wheel(Runtime, Id, X, Y, Delta); return 1; }
        catch (Exception) { return 0; }
    }

    private static void Log(nint Context, nint Level, nint Message)
    {
        try { Console.Error.WriteLine(Marshal.PtrToStringUTF8(Message)); }
        catch (IOException) { }
    }

    private int Run(PreparedProject Project, bool AllowNative)
    {
        Runtime = Project.CreateRuntime();
        if (Project.DiagnosticMode == 1) Lui_SetLogCallback(Runtime, 0, Output);
        Callbacks = new Services { StructSize = (uint)Marshal.SizeOf<Services>(), Version = 1,
            Surface = Changed, Pump = Pump, Wheel = Wheel };
        Renderer = Lui_CreateDirect2D(Runtime, ref Callbacks);
        if (Renderer == 0) throw new InvalidOperationException("[LUI:Direct2D] Initialization failed");
        Wake = Lui_Direct2DWakeWindow(Renderer);
        Project.Configure(Runtime, true, AllowNative, () =>
        {
            if (Lui_InstallWindowsDesktopV1(Runtime) != 0)
                throw new InvalidOperationException("[LUI:Desktop] Installation failed");
            RegisterDesktopProject(Project, AllowNative, PostDesktopInventory);
        });
        foreach (var Asset in Project.Manifest.GetProperty("Assets").EnumerateArray())
        {
            string Name = Asset.GetString()!;
            using var Stream = File.OpenRead(Path.Combine(Path.GetDirectoryName(Project.ManifestPath)!, Name));
            if (Stream.Length is 0 or > 1048576) continue;
            byte[] Data = new byte[Stream.Length];
            Stream.ReadExactly(Data);
            if (Lui_Direct2DCapture(Renderer, Name, Data, (uint)Data.Length) == 0)
                throw new InvalidOperationException("[LUI:Direct2D] Asset limit");
        }
        if (!Project.Run(Runtime) || Lui_Direct2DRun(Renderer) != 1)
        {
            Console.Error.WriteLine(Project.DiagnosticMode == 1 ? Project.Error(Runtime) : "[LUI:Direct2D] Project failed");
            return 1;
        }
        return 0;
    }

    public void Dispose()
    {
        if (Stopping) return;
        Stopping = true;
        Interlocked.Exchange(ref Wake, 0);
        try { StopDesktopServices(); }
        finally
        {
            if (Runtime != 0) Lui_Destroy(Runtime);
            StopDesktopInventory();
            if (Renderer != 0) Lui_ReleaseDirect2D(Renderer);
            GC.KeepAlive(this);
        }
    }

    [STAThread]
    private static int Main(string[] Args)
    {
        SetErrorMode(0x8003);
        if (Args.Length is < 2 or > 3 || Args[0] != "--project" || (Args.Length == 3 && Args[2] != "--allow-native"))
        {
            Console.Error.WriteLine("[LUI:Direct2D] Expected --project <lui.json> [--allow-native]");
            return 2;
        }
        if (OleInitialize(0) < 0) return 3;
        try
        {
            using var Project = new PreparedProject(Args[1], Path.Combine(AppContext.BaseDirectory, "LuiRuntime.dll"));
            using var Host = new Desktop();
            return Host.Run(Project, Args.Length == 3);
        }
        catch (Exception Error)
        {
            Console.Error.WriteLine("[LUI:Direct2D] Startup failed (" + Error.GetType().Name + ")");
            return 1;
        }
        finally { OleUninitialize(); }
    }

    [DllImport("kernel32")] private static extern uint SetErrorMode(uint Mode);
    [DllImport("ole32")] private static extern int OleInitialize(nint Reserved);
    [DllImport("ole32")] private static extern void OleUninitialize();
    [DllImport("user32")] private static extern bool GetWindowRect(nint Handle, out Rect Area);
    [DllImport("user32")] private static extern bool SetWindowPos(nint Handle, nint After, int X, int Y, int W, int H, uint Flags);
    [DllImport("user32")] private static extern bool SetForegroundWindow(nint Handle);
    [DllImport("LuiRuntime")] private static extern uint Lui_InstallWindowsDesktopV1(nint Runtime);
    [DllImport("LuiRuntime")] private static extern void Lui_SetLogCallback(nint Runtime, nint Context, OutputCallback Output);
    [DllImport("LuiRuntime")] private static extern void Lui_Destroy(nint Runtime);
    [DllImport("LuiDirect2D")] private static extern nint Lui_CreateDirect2D(nint Runtime, ref Services Hooks);
    [DllImport("LuiDirect2D")] private static extern int Lui_Direct2DRun(nint Renderer);
    [DllImport("LuiDirect2D")] private static extern void Lui_ReleaseDirect2D(nint Renderer);
    [DllImport("LuiDirect2D")] private static extern nint Lui_Direct2DWakeWindow(nint Renderer);
    [DllImport("LuiDirect2D")] private static extern void Lui_Direct2DWake(nint Handle);
    [DllImport("LuiDirect2D")] private static extern int Lui_Direct2DCapture(nint Renderer,
        [MarshalAs(UnmanagedType.LPUTF8Str)] string Name, byte[] Bytes, uint Length);
}
