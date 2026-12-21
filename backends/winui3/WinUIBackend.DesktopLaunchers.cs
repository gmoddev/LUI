using System.Collections.Concurrent;
using System.Runtime.InteropServices;
using System.Text;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    // Installed launchers are independent of window lifetimes. Only opaque
    // catalog identifiers and fixed system roles are accepted. No script-supplied
    // target paths, command lines, verbs or environment variables are accepted.
    protected sealed partial class DesktopMetrics
    {
        private sealed record Launcher(string Key, string Name, string ParsingName, bool Portable = false,
            string? AppId = null, string? Target = null);

        private sealed partial class Catalog(bool Discover, bool HasShell, ApplicationChanges? Changes)
        {
            public readonly Dictionary<string, Launcher?> Matches = new(StringComparer.OrdinalIgnoreCase);
            public readonly Dictionary<string, Launcher> Entries = new(StringComparer.Ordinal);
            public readonly ConcurrentDictionary<(string Key, int Pixels), byte[]> Icons = new();
            public volatile bool Stopped;
            public volatile bool Ready;
            public int Changed;

            public void Load()
            {
                try
                {
                    if (Discover) LoadRetained();
                    if (!HasShell) return;
                    try { LoadRegistered(); }
                    catch (Exception) { /* The other sources still work if AppsFolder is offline. */ }
                    if (!Discover || Stopped) return;
                    try { LoadPinned(); }
                    catch (Exception) { /* Recover any usable pins. */ }
                    if (!Stopped) LoadPrograms();
                }
                catch (Exception) { /* Retain usable entries if the shell is restarting. */ }
                finally
                {
                    IndexApplications();
                    Ready = true;
                    Interlocked.Exchange(ref Changed, 1);
                }
            }

            public byte[] Icon(Launcher App, int Pixels = 32)
            {
                var Slot = (App.Key, Pixels);
                if (Icons.TryGetValue(Slot, out var Cached)) return Cached;
                if (Icons.Count >= 128 && CompletedIcons.TryDequeue(out var OldKey)) Icons.TryRemove(OldKey, out _);
                if (Icons.Count < 128 && Icons.TryAdd(Slot, []))
                {
                    // Shell icon handlers may touch disk. Never run them in an
                    // input callback or block the UI dispatcher on a cache miss.
                    _ = Task.Run(() =>
                    {
                        if (Stopped) return;
                        try { Icons[Slot] = ShellIcon(App.ParsingName, Pixels); }
                        catch (Exception) { }
                        CompletedIcons.Enqueue(Slot);
                        if (Discover) Interlocked.Exchange(ref IconsChanged, 1);
                        else Interlocked.Exchange(ref Changed, 1);
                    });
                }
                return [];
            }
        }

        private Catalog? Launchers;
        private nint LauncherInventory;
        private byte[]? LauncherBytes;

        [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern int Lui_WindowsApplicationIdentity(nint Provider, nint Id, uint Length, StringBuilder Text, uint Size);

        public void RegisterLaunchers(nint Runtime, nint Inventory, bool Granted)
        {
            const string Service = "DesktopLaunchers";
            Register(Runtime, Service, "Match", "(Self: DesktopLaunchers, Id: string) -> string", MatchLauncher);
            Register(Runtime, Service, "Name", "(Self: DesktopLaunchers, Key: string) -> string", LauncherName);
            Register(Runtime, Service, "Icon", "(Self: DesktopLaunchers, Key: string) -> string", LauncherIcon);
            Register(Runtime, Service, "Launch", "(Self: DesktopLaunchers, Key: string) -> number", Launch);
            Register(Runtime, Service, "SystemTool", "(Self: DesktopLaunchers, Role: string, Open: boolean) -> number", SystemTool);
            if (Lui_RegisterHostSignal(Runtime, Service, "Changed", "Signal") != 1)
                throw new InvalidOperationException("[LUI:DesktopLaunchers] Signal registration failed");
            if (!Granted || Inventory == 0 || (!ApplicationAccess && FindWindow("Shell_TrayWnd", null) == 0)) return;
            LauncherInventory = Inventory;
            Launchers = BeginCatalog();
        }

        public void StopLaunchers()
        {
            if (Launchers != null) Launchers.Stopped = true;
            if (LoadingCatalog != null) LoadingCatalog.Stopped = true;
            LoadingCatalog = Launchers = null;
            LauncherInventory = 0;
            PinWatch?.Dispose();
            PinWatch = null;
            ProgramChanges?.Dispose();
            ProgramChanges = null;
        }

        public void PumpLaunchers(nint Runtime)
        {
            if (ApplicationAccess) PumpApplications(Runtime);
            var Items = Launchers;
            if (Items == null || Interlocked.Exchange(ref Items.Changed, 0) == 0) return;
            Value Empty = default;
            if (Lui_EmitHostSignal(Runtime, "DesktopLaunchers", "Changed", ref Empty, 0) != 1)
                Interlocked.Exchange(ref Items.Changed, 1);
        }

        // The ABI copies this buffer immediately on return from a host call.
        private Value ReplyBytes(byte[] Bytes)
        {
            if (Bytes.Length > MaxIconPixels * MaxIconPixels * 4) Bytes = [];
            if (LauncherBytes == null || Bytes.Length > LauncherBytes.Length)
                LauncherBytes = GC.AllocateArray<byte>(Math.Max(4096, Bytes.Length), pinned: true);
            int Size = Bytes.Length <= LauncherBytes.Length ? Bytes.Length : 0;
            if (Size != 0) Bytes.CopyTo(LauncherBytes, 0);
            return new Value { Size = (uint)ValueSize, Type = 3, TextLength = (ulong)Size,
                Text = Marshal.UnsafeAddrOfPinnedArrayElement(LauncherBytes, 0) };
        }

        private int MatchLauncher(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = ReplyBytes([]);
            if (Count != 1 || Argument(Args, 0).Type != 3) return 0;
            var Raw = Argument(Args, 0);
            if (Launchers is not { Ready: true } Items || Raw.TextLength is 0 or > 24) return 1;
            var Identity = new StringBuilder(2048);
            if (ApplicationAccess)
            {
                var Window = Lui_ResolveWindowsInventory(LauncherInventory, Raw.Text, (uint)Raw.TextLength);
                if (Window == 0) return 1;
                string? Id = WindowApplication(Window);
                if (Id != null && Items.Matches.TryGetValue(Id, out var Exact) && Exact != null)
                {
                    Output = ReplyBytes(Encoding.UTF8.GetBytes(Exact.Key));
                    return 1;
                }
            }
            if (Lui_WindowsApplicationIdentity(LauncherInventory, Raw.Text, (uint)Raw.TextLength, Identity, 2048) == 1)
            {
                string Locator = Identity.ToString();
                if (!Items.Matches.TryGetValue(Locator, out var App) && ApplicationAccess)
                    App = Items.PortableApplication(Locator);
                if (App != null) Output = ReplyBytes(Encoding.UTF8.GetBytes(App.Key));
            }
            return 1;
        }

        private Launcher? ResolveLauncher(nint Args, uint Count)
        {
            if (Count != 1 || Launchers is not { Ready: true } Items) return null;
            var Raw = Argument(Args, 0);
            if (Raw.Type != 3 || Raw.Text == 0 || Raw.TextLength != 32) return null;
            var Key = Marshal.PtrToStringUTF8(Raw.Text, 32);
            return Key != null && Items.Entries.TryGetValue(Key, out var App) ? App : null;
        }

        private int LauncherName(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = ReplyBytes(Encoding.UTF8.GetBytes(ResolveLauncher(Args, Count)?.Name ?? ""));
            return 1;
        }

        private int LauncherIcon(nint Context, nint Args, uint Count, out Value Output)
        {
            var App = ResolveLauncher(Args, Count);
            Output = ReplyBytes(App != null ? Launchers!.Icon(App) : []);
            return 1;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct ExecuteInfo
        {
            public uint Size, Mask;
            public nint Window, Verb, File, Parameters, Directory;
            public int Show;
            public nint Instance, IdList, Class, ClassKey;
            public uint Hotkey;
            public nint Icon, Process;
        }

        [DllImport("shell32", CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern int SHParseDisplayName(string Name, nint Context, out nint IdList, uint Flags, nint Attributes);
        [DllImport("shell32", ExactSpelling = true)]
        private static extern bool ShellExecuteExW(ref ExecuteInfo Data);

        // A capability query (Open=false) has no shell side effects. Never
        // interpret an unknown role as a path, command or protocol handler.
        private int SystemTool(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || Argument(Args, 0).Type != 3 || Argument(Args, 1).Type != 1) return 0;
            var Raw = Argument(Args, 0);
            if (Launchers == null || Raw.Text == 0 || Raw.TextLength is 0 or > 32) return 1;
            var Target = Marshal.PtrToStringUTF8(Raw.Text, (int)Raw.TextLength) switch
            {
                "SystemMonitor" => System.IO.Path.Combine(Environment.SystemDirectory, "Taskmgr.exe"),
                "PanelPreferences" => "ms-settings:taskbar",
                _ => null,
            };
            if (Target == null) return 1;
            if (Argument(Args, 1).Boolean == 0) { Output = Result(1); return 1; }
            var File = Marshal.StringToCoTaskMemUni(Target);
            try
            {
                var Data = new ExecuteInfo { Size = (uint)Marshal.SizeOf<ExecuteInfo>(),
                    File = File, Mask = 0x400, Show = 1 }; // SEE_MASK_FLAG_NO_UI
                if (ShellExecuteExW(ref Data)) Output = Result(1);
            }
            finally { Marshal.FreeCoTaskMem(File); }
            return 1;
        }

        private int Launch(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (ResolveLauncher(Args, Count) is not { } App) return 1;
            if (App.Portable)
            {
                if (LaunchPortable(App)) Output = Result(1);
                return 1;
            }
            if (SHParseDisplayName(App.ParsingName, 0, out nint Item, 0, 0) < 0 || Item == 0) return 1;
            try
            {
                const uint InvokeIdList = 12, NoErrorUi = 0x400;
                var Data = new ExecuteInfo { Size = (uint)Marshal.SizeOf<ExecuteInfo>(),
                    IdList = Item, Mask = InvokeIdList | NoErrorUi, Show = 1 };
                if (ShellExecuteExW(ref Data)) Output = Result(1);
            }
            finally { Marshal.FreeCoTaskMem(Item); }
            return 1;
        }

        [ComImport, Guid("BCC18B79-BA16-442F-80C4-8A59C30C463B"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IShellItemImageFactory
        {
            [PreserveSig] int GetImage(Point Size, int Flags, out nint Bitmap);
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct BitmapInfo
        {
            public uint Size;
            public int Width, Height;
            public ushort Planes, Bits;
            public uint Compression, ImageSize;
            public int ScaleX, ScaleY;
            public uint Colors, Important, Palette;
        }

        [DllImport("shell32", CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern int SHCreateItemFromParsingName(string Name, nint Context, ref Guid Id, out IShellItemImageFactory Factory);
        [DllImport("gdi32")] private static extern bool DeleteObject(nint Object);
        [DllImport("gdi32")] private static extern nint CreateCompatibleDC(nint DC);
        [DllImport("gdi32")] private static extern bool DeleteDC(nint DC);
        [DllImport("gdi32")] private static extern int GetDIBits(nint DC, nint Bitmap, uint Start, uint Lines,
            [Out] byte[] Bits, ref BitmapInfo Info, uint Usage);

        private static byte[] ShellIcon(string Name, int Edge)
        {
            var Id = typeof(IShellItemImageFactory).GUID;
            if (SHCreateItemFromParsingName(Name, 0, ref Id, out var Factory) < 0) return [];
            nint Bitmap = 0, DC = 0;
            try
            {
                // Ask for higher resolution at intermediate shell sizes. Shell
                // sources are often native at 16, 32 and 48 physical pixels.
                int Size = Edge is 16 or 32 or 48 or >= 64 ? Edge : 2 * Edge;
                const int IconOnly = 4, ScaleUp = 0x100;
                if (Factory.GetImage(new Point { X = Size, Y = Size }, IconOnly | ScaleUp, out Bitmap) < 0 || Bitmap == 0)
                    return [];
                if (BitmapDescription(Bitmap, Marshal.SizeOf<ShellBitmap>(), out var Source) == 0 ||
                    Source.Width != Source.Height || Source.Width < 1 || Source.Width > 256) return [];
                Size = Source.Width;
                DC = CreateCompatibleDC(0);
                if (DC == 0) return [];
                var Pixels = new byte[Size * Size * 4];
                var Info = new BitmapInfo { Size = 40, Width = Size, Height = -Size, Planes = 1, Bits = 32 };
                if (GetDIBits(DC, Bitmap, 0, (uint)Size, Pixels, ref Info, 0) != Size) return [];
                return IconPixels(Pixels, Size, Edge);
            }
            finally
            {
                if (Bitmap != 0) DeleteObject(Bitmap);
                if (DC != 0) DeleteDC(DC);
                Marshal.ReleaseComObject(Factory);
            }
        }
    }
}
