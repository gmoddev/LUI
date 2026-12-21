using System.IO;
using Microsoft.Win32;
using System.Buffers.Binary;
using System.Collections.Concurrent;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // Windows exposes an application's own pin state, but no portable
        // ordered enumeration. Read Explorer's private data as an optional
        // hint. Accept complete PIDLs only and never execute a registry blob.
        private const string Taskband = Explorer + @"\Taskband";
        private static string ApplicationKey(string Id) =>
            Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(Id)).AsSpan(0, 16));

        [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
        private static extern nint Lui_ResolveWindowsInventory(nint Provider, nint Id, uint Length);
        [DllImport("shell32", ExactSpelling = true)]
        private static extern int SHGetNameFromIDList(byte[] IdList, uint Mode, out nint Name);

        [StructLayout(LayoutKind.Sequential)]
        private struct PropertyKey { public Guid Format; public uint Id; }
        [StructLayout(LayoutKind.Explicit, Size = 24)]
        private struct PropertyValue
        {
            [FieldOffset(0)] public ushort Type;
            [FieldOffset(8)] public nint Text;
        }
        [ComImport, Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IPropertyStore
        {
            [PreserveSig] int GetCount(out uint Count);
            [PreserveSig] int GetAt(uint At, out PropertyKey Key);
            [PreserveSig] int GetValue(ref PropertyKey Key, out PropertyValue Value);
        }
        [DllImport("shell32", ExactSpelling = true)]
        private static extern int SHGetPropertyStoreForWindow(nint Window, ref Guid Id, out IPropertyStore Store);
        [DllImport("ole32", ExactSpelling = true)]
        private static extern int PropVariantClear(ref PropertyValue Value);

        private static string? WindowApplication(nint Window)
        {
            Guid Id = typeof(IPropertyStore).GUID;
            if (SHGetPropertyStoreForWindow(Window, ref Id, out var Store) < 0) return null;
            try
            {
                return ReadProperty(Store, ApplicationProperty);
            }
            catch (COMException) { return null; }
            finally { Marshal.ReleaseComObject(Store); }
        }

        // Read previously retained portable programs only from our own cache.
        // The Luau caller cannot pass a path, verb, arguments or shell command.
        private static readonly string PortableDirectory = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "LUI", "DesktopApplications");
        private static bool ProgramPath(string? FileName)
        {
            if (FileName is not { Length: > 6 and <= 2048 } || !Path.IsPathFullyQualified(FileName) ||
                FileName[1] != ':' || !char.IsAsciiLetter(FileName[0]) || FileName[2] != '\\' ||
                FileName.AsSpan(2).IndexOfAny(':', '\0') >= 0 || !FileName.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
                return false;
            string Leaf = Path.GetFileName(FileName).ToLowerInvariant();
            return Leaf is not ("explorer.exe" or "applicationframehost.exe" or "dllhost.exe" or "rundll32.exe" or
                "shellexperiencehost.exe" or "searchhost.exe" or "startmenuexperiencehost.exe" or "svchost.exe");
        }
        private static bool LaunchPortable(Launcher App)
        {
            try
            {
                if (!ProgramPath(App.ParsingName) || !File.Exists(App.ParsingName)) return false;
                using var Child = Process.Start(new ProcessStartInfo(App.ParsingName)
                {
                    WorkingDirectory = Path.GetDirectoryName(App.ParsingName)!,
                    UseShellExecute = false, CreateNoWindow = true
                });
                return Child != null;
            }
            catch (Exception) { return false; }
        }

        private sealed partial class Catalog
        {
            public readonly List<string> Pins = new();
            public readonly ConcurrentQueue<(string Key, int Pixels)> CompletedIcons = new();
            public int IconsChanged;
            public int PinStatus = 1;
            private static string PortableKey(string PathName) => ApplicationKey("exe:" + PathName.ToUpperInvariant());

            public Launcher? PortableApplication(string Locator)
            {
                if (!ProgramPath(Locator)) return null;
                var Key = PortableKey(Locator);
                if (Entries.TryGetValue(Key, out var Existing)) return Existing;
                if (Entries.Count >= MaxEntries) return null;
                var App = new Launcher(Key, Path.GetFileNameWithoutExtension(Locator), Locator, true);
                Entries[Key] = App;
                // A first sighting after the initial snapshot happens on the UI
                // thread. Invalidate the consumer's cached query exactly once.
                if (Ready)
                {
                    SearchEntries.Add(SearchItem(App));
                    Interlocked.Exchange(ref Changed, 1);
                }
                return App;
            }

            private void LoadRetained()
            {
                if (!Directory.Exists(PortableDirectory)) return;
                try
                {
                    foreach (var FileName in Directory.EnumerateFiles(PortableDirectory, "*.app").Take(256))
                    {
                        try
                        {
                            if (Stopped) return;
                            if (new FileInfo(FileName).Length > 8192) continue;
                            string Target = File.ReadAllText(FileName);
                            if (Path.GetFileNameWithoutExtension(FileName) == PortableKey(Target) && ProgramPath(Target) && File.Exists(Target))
                                PortableApplication(Target);
                        }
                        catch (Exception) { }
                    }
                }
                catch (Exception) { }
            }

            internal static bool ParsePins(byte[] Data, List<byte[]> Items)
            {
                if (Data.Length is < 1 or > 1048576) return false;
                int At = 0;
                while (At < Data.Length)
                {
                    if (Data[At] == 255) return At + 1 == Data.Length;
                    if (Items.Count >= 128 || Data.Length - At < 7 || Data[At] != 0) return false;
                    int Size = BinaryPrimitives.ReadInt32LittleEndian(Data.AsSpan(At + 1));
                    At += 5;
                    if (Size is < 4 or > 65536 || Size > Data.Length - At) return false;
                    int End = At + Size, Cursor = At;
                    while (Cursor < End - 2)
                    {
                        int Length = BinaryPrimitives.ReadUInt16LittleEndian(Data.AsSpan(Cursor));
                        if (Length < 2 || Length > End - Cursor - 2) return false;
                        Cursor += Length;
                    }
                    if (Cursor != End - 2 || Data[Cursor] != 0 || Data[Cursor + 1] != 0) return false;
                    Items.Add(Data[At..End]);
                    At = End;
                }
                return false;
            }

            private static string? ParsingName(byte[] Item)
            {
                if (SHGetNameFromIDList(Item, 0x80028000, out nint Text) < 0 || Text == 0) return null;
                try { return Marshal.PtrToStringUni(Text); }
                finally { Marshal.FreeCoTaskMem(Text); }
            }

            private void LoadPinned()
            {
                string Root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    @"Microsoft\Internet Explorer\Quick Launch\User Pinned");
                string Direct = Path.Combine(Root, "TaskBar");
                string Implicit = Path.Combine(Root, "ImplicitAppShortcuts");
                var Items = new List<byte[]>();
                var Results = new List<string>();
                try
                {
                    using RegistryKey? Key = Registry.CurrentUser.OpenSubKey(Taskband, false);
                    if (Key?.GetValue("Favorites") is byte[] Data && ParsePins(Data, Items))
                    {
                        PinStatus = 2;
                        foreach (var Item in Items)
                            if (ParsingName(Item) is { } Name) Results.Add(Name);
                    }
                }
                catch (Exception) { PinStatus = 1; }
                if (PinStatus != 2 && Directory.Exists(Direct))
                    Results = Directory.EnumerateFiles(Direct, "*.lnk").OrderBy(Path.GetFileName).Take(128).ToList();
                var PinnedPaths = new Dictionary<string, Launcher?>(StringComparer.OrdinalIgnoreCase);
                foreach (string Locator in Results)
                {
                    if (Stopped || Pins.Count >= 64) break;
                    try
                    {
                        if (string.IsNullOrWhiteSpace(Locator) || Locator.Length > 2048) continue;
                        if (Matches.TryGetValue(Locator, out var Registered) && Registered != null &&
                            Registered.ParsingName.Equals(@"shell:AppsFolder\" + Locator, StringComparison.OrdinalIgnoreCase))
                        {
                            if (!Pins.Contains(Registered.Key)) Pins.Add(Registered.Key);
                            continue;
                        }
                        if (!Locator.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase) || !Path.IsPathFullyQualified(Locator)) continue;
                        var Full = Path.GetFullPath(Locator);
                        var Parent = Path.GetDirectoryName(Full);
                        if (Parent == null || !(Parent.Equals(Direct, StringComparison.OrdinalIgnoreCase) ||
                            string.Equals(Path.GetDirectoryName(Parent), Implicit, StringComparison.OrdinalIgnoreCase))) continue;
                        if (!File.Exists(Full)) continue;
                        if (DescribeShortcut(Full) is not { } Info) continue;
                        string? Target = Info.Target;
                        string? Id = Info.AppId;
                        string Title = Info.Title;
                        Launcher? Known = null;
                        if (!string.IsNullOrEmpty(Id)) Matches.TryGetValue(Id, out Known);
                        if (Known == null && !string.IsNullOrEmpty(Target)) Matches.TryGetValue(Target, out Known);
                        if (Known == null && !ProgramPath(Target)) continue;
                        string Key = Known?.Key ?? ApplicationKey("link:" + Full.ToUpperInvariant());
                        if (Pins.Contains(Key)) Key = ApplicationKey("link:" + Full.ToUpperInvariant());
                        if (Pins.Contains(Key)) continue;
                        // Preserve the actual shortcut's profile, arguments and working directory.
                        var App = new Launcher(Key, Title, Full, AppId: Id ?? Known?.AppId, Target: Target);
                        Entries[Key] = App;
                        Pins.Add(Key);
                        if (!string.IsNullOrWhiteSpace(Id)) Matches[Id] = App;
                        if (ProgramPath(Target) && !PinnedPaths.TryAdd(Target!, App)) PinnedPaths[Target!] = null;
                    }
                    catch (Exception) { /* A single removed shortcut cannot invalidate its neighbours. */ }
                }
                foreach (var (PathName, App) in PinnedPaths) Matches[PathName] = App;
            }
        }

        private Catalog? LoadingCatalog;
        private PreferenceWatch? PinWatch;
        private long ReloadAt;
        private bool ApplicationAccess;

        public void RegisterApplications(nint Runtime, bool Granted)
        {
            const string Service = "DesktopApplications";
            Register(Runtime, Service, "Pinned", "(Self: DesktopApplications) -> string", PinnedKeys);
            Register(Runtime, Service, "Search", "(Self: DesktopApplications, Query: string) -> string", SearchApplications);
            Register(Runtime, Service, "Retain", "(Self: DesktopApplications, Key: string) -> number", RetainApplication);
            Register(Runtime, Service, "Status", "(Self: DesktopApplications) -> number", CatalogStatus);
            Register(Runtime, Service, "Refresh", "(Self: DesktopApplications) -> number", RefreshCatalog);
            if (Lui_RegisterHostSignal(Runtime, Service, "IconsChanged", "Signal") != 1)
                throw new InvalidOperationException("[LUI:DesktopApplications] Signal registration failed");
            ApplicationAccess = Granted;
            if (!Granted) return;
            try
            {
                if (Registry.CurrentUser.OpenSubKey(Taskband, false) is { } Key)
                {
                    var Watch = new PreferenceWatch(Key);
                    if (Watch.Arm()) PinWatch = Watch;
                    else Watch.Dispose();
                }
            }
            catch (Exception Error) when (PreferenceError(Error)) { }
        }

        private Catalog BeginCatalog()
        {
            bool Shell = FindWindow("Shell_TrayWnd", null) != 0;
            if (Shell && ApplicationAccess) ProgramChanges ??= new ApplicationChanges();
            var Items = new Catalog(ApplicationAccess, Shell, ProgramChanges);
            var Worker = new Thread(Items.Load) { IsBackground = true, Name = "LUI desktop applications" };
            Worker.SetApartmentState(ApartmentState.STA);
            Worker.Start();
            return Items;
        }

        private void PumpApplications(nint Runtime)
        {
            if (Launchers == null) return;
            if (ProgramChanges?.Pending() == true)
                ReloadAt = Environment.TickCount64 + 600;
            if (PinWatch?.Signaled() == true)
            {
                if (!PinWatch.Arm()) { PinWatch.Dispose(); PinWatch = null; }
                ReloadAt = Environment.TickCount64 + 450;
            }
            if (LoadingCatalog is { Ready: true } Next)
            {
                Launchers.Stopped = true;
                Launchers = Next;
                LoadingCatalog = null;
            }
            if (ReloadAt > 0 && Environment.TickCount64 >= ReloadAt && LoadingCatalog == null && Launchers.Ready)
            {
                ReloadAt = 0;
                LoadingCatalog = BeginCatalog();
            }
            if (Interlocked.Exchange(ref Launchers.IconsChanged, 0) == 0) return;
            Value Empty = default;
            if (Lui_EmitHostSignal(Runtime, "DesktopApplications", "IconsChanged", ref Empty, 0) != 1)
                Interlocked.Exchange(ref Launchers.IconsChanged, 1);
        }

        private int CatalogStatus(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result(!ApplicationAccess || Launchers == null ? -1 : Launchers.Ready ? Launchers.PinStatus : 0);
            return 1;
        }

        private int RefreshCatalog(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (!ApplicationAccess || Launchers == null) return 1;
            if (LoadingCatalog == null) ReloadAt = Environment.TickCount64;
            Output = Result(1);
            return 1;
        }

        private int PinnedKeys(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = ReplyBytes(ApplicationAccess && Launchers is { Ready: true } Items ?
                Encoding.ASCII.GetBytes(string.Join("\n", Items.Pins)) : []);
            return 1;
        }

        private unsafe int SearchApplications(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = ReplyBytes([]);
            if (Count != 1 || Argument(Args, 0).Type != 3) return 0;
            var Raw = Argument(Args, 0);
            if (!ApplicationAccess || Launchers is not { Ready: true } Items || Raw.TextLength > 256 ||
                (Raw.TextLength != 0 && Raw.Text == 0)) return 1;
            // ReplyBytes already pinned a 4 KiB or larger scratch buffer.
            // Only the owner calls Search. The runtime copies the result
            // immediately after this synchronous method returns.
            var Utf8 = new ReadOnlySpan<byte>((void*)Raw.Text, (int)Raw.TextLength);
            Span<char> Text = stackalloc char[256];
            ReadOnlySpan<char> Query = Text[..Encoding.UTF8.GetChars(Utf8, Text)];
            Output.TextLength = (ulong)Items.Search(Query.Trim(), LauncherBytes.AsSpan());
            return 1;
        }

        private int RetainApplication(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (!ApplicationAccess || ResolveLauncher(Args, Count) is not { } App) return 1;
            if (App.Portable)
            {
                try
                {
                    if (!ProgramPath(App.ParsingName) || !File.Exists(App.ParsingName)) return 1;
                    Directory.CreateDirectory(PortableDirectory);
                    var FileName = Path.Combine(PortableDirectory, App.Key + ".app");
                    if (!File.Exists(FileName) && Directory.EnumerateFiles(PortableDirectory, "*.app").Take(256).Count() >= 256) return 1;
                    File.WriteAllText(FileName, App.ParsingName);
                }
                catch (Exception) { return 1; }
            }
            Output = Result(1);
            return 1;
        }
    }
}
