using Microsoft.Win32;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // Recent and Frequent are the two categories Windows exposes through
        // IApplicationDocumentLists. No automaticDestinations files are parsed.
        [ComImport, Guid("3C594F9F-9F30-47A1-979A-C9E83D3D0A06"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IApplicationDocumentLists
        {
            [PreserveSig] int SetAppID([MarshalAs(UnmanagedType.LPWStr)] string AppId);
            [PreserveSig] int GetList(uint Category, uint Count, ref Guid Interface, out IObjectArray Items);
        }

        [ComImport, Guid("92CA9DCD-5622-4BBA-A805-5E9F541BD8C9"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IObjectArray
        {
            [PreserveSig] int GetCount(out uint Count);
            [PreserveSig] int GetAt(uint Index, ref Guid Interface, out IShellEntry Item);
        }
        [DllImport("shell32", ExactSpelling = true)]
        private static extern int SHOpenFolderAndSelectItems(nint Item, uint Children, nint ChildIds, uint Flags);

        private const string ExplorerPolicy = @"Software\Microsoft\Windows\CurrentVersion\Policies\Explorer";
        private static bool CanListDocuments()
        {
            if (ReadSetting(Advanced, "Start_TrackDocs") == 0) return false;
            foreach (string PolicyName in new[] { "NoRecentDocsHistory", "NoRecentDocsMenu" })
                if (ReadSetting(ExplorerPolicy, PolicyName) == 1 ||
                    ReadSetting(ExplorerPolicy, PolicyName, Registry.LocalMachine) == 1) return false;
            return true;
        }

        private sealed record Destination(string Key, string Name, string PathName);
        private sealed class DestinationQuery(string App, string Kind, string AppId)
        {
            public readonly string LauncherKey = App;
            public readonly string Category = Kind;
            public readonly List<Destination> Items = new();
            public volatile bool Complete, Retired;
            public bool Published;

            public void Read()
            {
                try
                {
                    if (!CanListDocuments() || Retired) return;
                    var Type = System.Type.GetTypeFromCLSID(new("86BEC222-30F2-47E0-9F25-60D11CD75C28"));
                    if (Type == null || Activator.CreateInstance(Type) is not IApplicationDocumentLists Lists) return;
                    try
                    {
                        Guid ArrayId = typeof(IObjectArray).GUID, ShellId = typeof(IShellEntry).GUID;
                        if (Lists.SetAppID(AppId) < 0 ||
                            Lists.GetList(Category == "Recent" ? 0U : 1U, 24, ref ArrayId, out var List) < 0) return;
                        try
                        {
                            if (List.GetCount(out uint Count) < 0) return;
                            for (uint At = 0; !Retired && At < Math.Min(Count, 24U) && Items.Count < 12; ++At)
                            {
                                if (List.GetAt(At, ref ShellId, out var Item) < 0) continue;
                                try
                                {
                                    var Full = ShellName(Item, 0x80058000); // SIGDN_FILESYSPATH
                                    if (Full == null || !Document(Full) || !File.Exists(Full) ||
                                        Items.Any(Other => Other.PathName.Equals(Full, StringComparison.OrdinalIgnoreCase))) continue;
                                    Items.Add(new(Guid.NewGuid().ToString("N"), Path.GetFileName(Full), Full));
                                }
                                catch (Exception) { /* Missing file, virtual item or unsupported shell extension. */ }
                                finally { Marshal.ReleaseComObject(Item); }
                            }
                        }
                        finally { Marshal.ReleaseComObject(List); }
                    }
                    finally { Marshal.ReleaseComObject(Lists); }
                }
                catch (Exception) { /* Not every app publishes standard categories. */ }
                finally { Complete = true; }
            }
        }

        // Open only common document types and media in the default handler.
        // Shell tasks, shortcuts, commands, UNC paths and scripts are excluded.
        private static bool Document(string Full)
        {
            if (Full.Length is < 4 or > 2048 || !Path.IsPathFullyQualified(Full) ||
                !char.IsAsciiLetter(Full[0]) || Full[1] != ':' || Full[2] != '\\' || Full.AsSpan(2).IndexOf(':') >= 0)
                return false;
            return Path.GetExtension(Full).ToLowerInvariant() is
                ".txt" or ".md" or ".pdf" or ".rtf" or ".json" or ".xml" or ".log" or ".csv" or ".tsv" or
                ".doc" or ".docx" or ".odt" or ".xlsx" or ".ods" or ".pptx" or ".odp" or ".epub" or
                ".png" or ".jpg" or ".jpeg" or ".webp" or ".gif" or ".bmp" or ".tiff" or ".heic" or
                ".mp3" or ".wav" or ".flac" or ".ogg" or ".m4a" or ".mp4" or ".mov" or ".mkv" or ".webm";
        }

        private static bool RevealFile(string Full)
        {
            if (!File.Exists(Full) || SHParseDisplayName(Full, 0, out var Item, 0, 0) < 0 || Item == 0) return false;
            try { return SHOpenFolderAndSelectItems(Item, 0, 0, 0) >= 0; }
            finally { Marshal.FreeCoTaskMem(Item); }
        }

        private bool DestinationAccess;
        private DestinationQuery? Destinations;
        public void RegisterDestinations(nint Runtime, bool Granted)
        {
            const string Service = "DesktopDestinations";
            Register(Runtime, Service, "Available", "(Self: DesktopDestinations, Key: string, Kind: string) -> number", DestinationAvailable);
            Register(Runtime, Service, "Location", "(Self: DesktopDestinations, Key: string) -> number", OpenLocation);
            Register(Runtime, Service, "Read", "(Self: DesktopDestinations, Key: string, Kind: string) -> string", ReadDestinations);
            Register(Runtime, Service, "Name", "(Self: DesktopDestinations, Token: string) -> string", DestinationName);
            Register(Runtime, Service, "Open", "(Self: DesktopDestinations, Token: string, Reveal: boolean) -> number", OpenDestination);
            Register(Runtime, Service, "Clear", "(Self: DesktopDestinations) -> number", ClearDestinations);
            if (Lui_RegisterHostSignal(Runtime, Service, "Changed", "Signal") != 1)
                throw new InvalidOperationException("[LUI:DesktopDestinations] Signal registration failed");
            DestinationAccess = Granted;
        }

        public void StopDestinations()
        {
            DestinationAccess = false;
            if (Destinations != null) Destinations.Retired = true;
            Destinations = null;
        }

        public void PumpDestinations(nint Runtime)
        {
            if (Destinations is not { Complete: true, Published: false } Query) return;
            Value Empty = default;
            if (Lui_EmitHostSignal(Runtime, "DesktopDestinations", "Changed", ref Empty, 0) == 1)
            {
                Query.Published = true;
                if (Query.Retired && Destinations == Query) Destinations = null;
            }
        }

        private static string? DestinationKind(nint Args)
        {
            var Kind = Argument(Args, 1);
            return Kind.Type == 3 && Kind.TextLength is > 0 and < 24 && Kind.Text != 0
                ? Marshal.PtrToStringUTF8(Kind.Text, (int)Kind.TextLength) : null;
        }

        private static string? LocationFor(Launcher App) =>
            App.Portable ? App.ParsingName : ProgramPath(App.Target) ? App.Target : null;

        private int DestinationAvailable(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (!DestinationAccess || Count != 2 || ResolveLauncher(Args, 1) is not { } App) return 1;
            var Kind = DestinationKind(Args);
            if (Kind == "Location" ? LocationFor(App) != null :
                Kind is "Recent" or "Frequent" && !string.IsNullOrWhiteSpace(App.AppId) && CanListDocuments()) Output = Result(1);
            return 1;
        }

        private int OpenLocation(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (!DestinationAccess || ResolveLauncher(Args, Count) is not { } App ||
                LocationFor(App) is not { } FileName || ForegroundId() == 0) return 1;
            try { if (RevealFile(FileName)) Output = Result(1); }
            catch (Exception) { }
            return 1;
        }

        private int ReadDestinations(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = ReplyBytes([]);
            if (!DestinationAccess || Count != 2 || ResolveLauncher(Args, 1) is not { AppId: { } Id } App ||
                DestinationKind(Args) is not { } Kind || Kind is not ("Recent" or "Frequent") ||
                ForegroundId() == 0 || !CanListDocuments()) return 1;
            if (Destinations is { Complete: true, Retired: false } Current && Current.LauncherKey == App.Key &&
                Current.Category == Kind)
            {
                Output = ReplyBytes(Encoding.ASCII.GetBytes(string.Join("\n", Current.Items.Select(Item => Item.Key))));
                return 1;
            }
            if (Destinations is not { Complete: false })
            {
                var Query = new DestinationQuery(App.Key, Kind, Id);
                try
                {
                    var Worker = new Thread(Query.Read) { IsBackground = true, Name = "LUI destinations" };
                    Worker.SetApartmentState(ApartmentState.STA);
                    Destinations = Query;
                    Worker.Start();
                }
                catch (Exception) { Destinations = null; return 1; }
            }
            Output = ReplyBytes("Pending"u8.ToArray());
            return 1;
        }

        private Destination? FindDestination(nint Args)
        {
            if (!DestinationAccess || Destinations is not { Complete: true, Retired: false } Query ||
                ForegroundId() == 0 || !CanListDocuments()) return null;
            var Token = Argument(Args, 0);
            if (Token.Type != 3 || Token.TextLength != 32 || Token.Text == 0) return null;
            string? Id = Marshal.PtrToStringUTF8(Token.Text, 32);
            return Query.Items.Find(Item => Item.Key == Id);
        }

        private int DestinationName(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = ReplyBytes(Count == 1 && FindDestination(Args) is { } Item ? Encoding.UTF8.GetBytes(Item.Name) : []);
            return 1;
        }

        private int OpenDestination(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || Argument(Args, 1).Type != 1 || FindDestination(Args) is not { } Item ||
                !Document(Item.PathName)) return 1;
            try
            {
                if (Argument(Args, 1).Boolean != 0)
                {
                    if (RevealFile(Item.PathName)) Output = Result(1);
                }
                else if (File.Exists(Item.PathName))
                {
                    var File = Marshal.StringToCoTaskMemUni(Item.PathName);
                    try
                    {
                        var Data = new ExecuteInfo { Size = (uint)Marshal.SizeOf<ExecuteInfo>(), File = File, Mask = 0x400, Show = 1 };
                        if (ShellExecuteExW(ref Data)) Output = Result(1);
                    }
                    finally { Marshal.FreeCoTaskMem(File); }
                }
            }
            catch (Exception) { }
            return 1;
        }

        private int ClearDestinations(nint Context, nint Args, uint Count, out Value Output)
        {
            if (Destinations != null) Destinations.Retired = true;
            if (Destinations?.Complete == true) Destinations = null;
            Output = Result(1);
            return 1;
        }
    }
}
