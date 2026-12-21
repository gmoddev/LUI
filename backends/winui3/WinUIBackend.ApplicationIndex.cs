using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Text;
using Microsoft.Win32;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        private const string AppPaths = @"Software\Microsoft\Windows\CurrentVersion\App Paths";

        [ComImport, Guid("00021401-0000-0000-C000-000000000046")]
        private class ShellLinkFile { }

        [ComImport, Guid("000214F9-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface ILocalShellLink
        {
            [PreserveSig] int GetPath([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder File,
                int Size, nint FindData, uint Flags);
        }

        // Read only the link itself. Do not ask the shell to resolve a moved
        // target, start a search, display a prompt, or load a thumbnail handler.
        private static ApplicationInfo? LocalShortcut(string Full, StringBuilder File)
        {
            const int ReadShared = 0x40;
            const uint RawPath = 4;
            var Link = new ShellLinkFile();
            try
            {
                ((IPersistFile)Link).Load(Full, ReadShared);
                File.Clear();
                if (((ILocalShellLink)Link).GetPath(File, File.Capacity, 0, RawPath) != 0 ||
                    File.Length == 0 || File.Length >= File.Capacity - 1) return null;
                string Target = File.ToString();
                if (Target.Contains('%')) Target = Environment.ExpandEnvironmentVariables(Target);
                var Store = (IPropertyStore)Link;
                return new(Path.GetFileNameWithoutExtension(Full), ReadProperty(Store, ApplicationProperty),
                    Target, !string.IsNullOrWhiteSpace(ReadProperty(Store, LinkArgumentsProperty)));
            }
            finally { Marshal.ReleaseComObject(Link); }
        }

        // The extra sources require DesktopApplications in addition to DesktopLaunchers.
        // Resolve paths and shell properties only on the catalog STA, never while typing.
        private sealed partial class Catalog
        {
            private const int MaxEntries = 3072, MaxIndexed = MaxEntries - 256;
            private sealed record SearchEntry(Launcher App, string? File, List<string>? Aliases);
            private readonly List<SearchEntry> SearchEntries = [];
            private readonly Dictionary<string, List<string>> Aliases = new(StringComparer.Ordinal);
            private readonly Dictionary<char, bool> Drives = new();

            private bool Local(string PathName)
            {
                if (PathName.Length < 3 || PathName[1] != ':' || PathName[2] != '\\' ||
                    !char.IsAsciiLetter(PathName[0]) || PathName.Length > 2048 ||
                    PathName.AsSpan(2).IndexOfAny(':', '\0', '"') >= 0) return false;
                char Letter = char.ToUpperInvariant(PathName[0]);
                if (!Drives.TryGetValue(Letter, out bool Allowed))
                    Drives[Letter] = Allowed = new DriveInfo(Letter.ToString()).DriveType is
                        DriveType.Fixed or DriveType.Removable or DriveType.Ram;
                return Allowed;
            }

            private string? Executable(string? Raw)
            {
                if (!ProgramPath(Raw) || !Local(Raw!)) return null;
                string Full = Path.GetFullPath(Raw!);
                if (!File.Exists(Full) || (File.GetAttributes(Full) & FileAttributes.ReparsePoint) != 0) return null;
                return Full;
            }

            private void Alias(Launcher Item, string Label)
            {
                if (Label.Length is 0 or > 128 || Label.Equals(Item.Name, StringComparison.OrdinalIgnoreCase)) return;
                if (!Aliases.TryGetValue(Item.Key, out var Names)) Aliases[Item.Key] = Names = [];
                if (Names.Count < 8 && !Names.Contains(Label, StringComparer.OrdinalIgnoreCase)) Names.Add(Label);
            }

            private void Shortcut(string Full, Dictionary<string, Launcher?> Additional, StringBuilder File)
            {
                // Do not resolve arbitrary shell namespace entries, document shortcuts or
                // URLs as applications. Keep real links when their launch arguments matter.
                if (!Local(Full) || new FileInfo(Full).Length > 1024 * 1024 ||
                    LocalShortcut(Full, File) is not { } Info || Executable(Info.Target) is not { } Target) return;
                string Name = Info.Title;
                if (Name.Length > 128 || string.IsNullOrWhiteSpace(Name) || Name.Any(char.IsControl)) return;
                string Leaf = Path.GetFileName(Target).ToLowerInvariant();
                if (Info.HasArguments && Leaf is "cmd.exe" or "powershell.exe" or "pwsh.exe" or "mshta.exe"
                    or "wscript.exe" or "cscript.exe" or "msiexec.exe" or "regsvr32.exe") return;

                Launcher? Known = null;
                if (Info.AppId != null) Matches.TryGetValue(Info.AppId, out Known);
                if (Known == null && !Matches.TryGetValue(Target, out Known))
                    Additional.TryGetValue(Target, out Known);
                if (Known != null && (string.Equals(Known.Target, Target, StringComparison.OrdinalIgnoreCase) ||
                    Known.Portable && Known.ParsingName.Equals(Target, StringComparison.OrdinalIgnoreCase)) &&
                    (!Info.HasArguments || Known.Name.Equals(Name, StringComparison.OrdinalIgnoreCase)))
                {
                    Alias(Known, Name);
                    return;
                }
                // A retained executable keeps its original key and launch policy.
                if (!Info.HasArguments && Entries.TryGetValue(PortableKey(Target), out var Retained))
                {
                    Alias(Retained, Name);
                    Additional.TryAdd(Target, Retained);
                    return;
                }
                string Key = ApplicationKey("link:" + Full.ToUpperInvariant());
                var Item = new Launcher(Key, Name, Full, Target: Target);
                if (!Entries.TryAdd(Key, Item)) return;
                // A supplemental link must never override an exact registration, a pin
                // or an ambiguity recorded by the shell. Match only unique new targets.
                if (!Additional.TryAdd(Target, Item) && Additional[Target]?.Key != Key) Additional[Target] = null;
            }

            private void RegisteredExecutables(RegistryKey Hive)
            {
                using var Root = Hive.OpenSubKey(AppPaths, false);
                if (Root == null) return;
                foreach (string Name in Root.GetSubKeyNames().Take(1024))
                {
                    if (Stopped || Entries.Count >= MaxIndexed) break;
                    if (Name.Length > 128 || !Name.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)) continue;
                    try
                    {
                        using var Key = Root.OpenSubKey(Name, false);
                        if (Key?.GetValue(null) is not string PathName) continue;
                        PathName = PathName.Trim();
                        if (PathName.Length > 2 && PathName[0] == '"' && PathName[^1] == '"') PathName = PathName[1..^1];
                        if (Executable(PathName) is not { } Target) continue;
                        if (!Matches.TryGetValue(Target, out var Item))
                        {
                            Item = PortableApplication(Target);
                            if (Item != null) Matches[Target] = Item;
                        }
                        if (Item != null) Alias(Item, Name);
                    }
                    catch (Exception) { /* A single stale registration can disappear at any point. */ }
                }
            }

            private void LoadPrograms()
            {
                var File = new StringBuilder(2050);
                var Additional = new Dictionary<string, Launcher?>(StringComparer.OrdinalIgnoreCase);
                foreach (var (Known, Tree) in ApplicationFolders)
                {
                    if (Stopped || Entries.Count >= MaxIndexed) break;
                    try
                    {
                        string Root = Environment.GetFolderPath(Known, Environment.SpecialFolderOption.DoNotVerify);
                        if (!Local(Root) || !Directory.Exists(Root)) continue;
                        Changes?.Observe(Root, Tree);
                        var Options = new EnumerationOptions
                        {
                            RecurseSubdirectories = Tree, MaxRecursionDepth = 8, IgnoreInaccessible = true,
                            AttributesToSkip = FileAttributes.Hidden | FileAttributes.System | FileAttributes.ReparsePoint
                        };
                        int Limit = Tree ? 2048 : 256;
                        foreach (string PathName in Directory.EnumerateFiles(Root, "*.lnk", Options).Take(Limit))
                        {
                            if (Stopped || Entries.Count >= MaxIndexed) break;
                            try { Shortcut(PathName, Additional, File); }
                            catch (Exception) { /* Keep the rest of the folder if one link is broken. */ }
                        }
                    }
                    catch (Exception) { /* A redirected or unavailable known folder is optional. */ }
                }
                foreach (var (Target, App) in Additional) Matches.TryAdd(Target, App);
                foreach (var Hive in new[] { Registry.CurrentUser, Registry.LocalMachine })
                {
                    if (Stopped) return;
                    try { RegisteredExecutables(Hive); }
                    catch (Exception Error) when (PreferenceError(Error)) { }
                }
            }

            private SearchEntry SearchItem(Launcher Item)
            {
                // Packaged apps may be rebranded while their registered
                // package name stays the same. Never index paths or publisher IDs.
                if (Item.AppId is { } Id && Id.Contains('!') && Id.IndexOf('_') is > 0 and <= 128)
                {
                    string PackageName = Id[..Id.IndexOf('_')];
                    if (PackageName.All(C => char.IsAsciiLetterOrDigit(C) || C is '.' or '-')) Alias(Item, PackageName);
                }
                string? Image = Item.Portable ? Item.ParsingName : Item.Target;
                return new(Item, ProgramPath(Image) ? Path.GetFileName(Image) : null, Aliases.GetValueOrDefault(Item.Key));
            }

            private void IndexApplications()
            {
                if (!Discover || Stopped) return;
                foreach (var Item in Entries.Values.OrderBy(Item => Item.Name, StringComparer.CurrentCultureIgnoreCase))
                    SearchEntries.Add(SearchItem(Item));
            }

            private static int Rank(SearchEntry Entry, ReadOnlySpan<char> Query)
            {
                int Label = Entry.App.Name.AsSpan().IndexOf(Query, StringComparison.CurrentCultureIgnoreCase);
                if (Label == 0 && Entry.App.Name.Length == Query.Length) return 0;
                int File = Entry.File.AsSpan().IndexOf(Query, StringComparison.OrdinalIgnoreCase);
                if (File == 0 && Entry.File!.Length == Query.Length) return 1;
                int Best = Label == 0 ? 2 : File == 0 ? 3 : Label > 0 ? 4 : File > 0 ? 5 : 6;
                if (Entry.Aliases != null)
                    foreach (string Other in Entry.Aliases)
                    {
                        int Start = Other.AsSpan().IndexOf(Query, StringComparison.CurrentCultureIgnoreCase);
                        if (Start >= 0) Best = Math.Min(Best, Start > 0 ? 5 : Other.Length == Query.Length ? 1 : 3);
                    }
                return Best;
            }

            // Six discrete ranks. Retain at most the first 96 indexes of
            // each rank in catalog order, preserving the original stable tie
            // break. No sort, per-keystroke lists or joined result string.
            public int Search(ReadOnlySpan<char> Query, Span<byte> Destination)
            {
                const int Limit = 96, Ranks = 6;
                Span<int> Counts = stackalloc int[Ranks];
                Counts.Clear();
                Span<int> MatchesByRank = stackalloc int[Ranks * Limit];
                for (int I = 0; I < SearchEntries.Count; ++I)
                {
                    int Score = Query.IsEmpty ? 0 : Rank(SearchEntries[I], Query);
                    if (Score >= Ranks || Counts[Score] == Limit) continue;
                    MatchesByRank[Score * Limit + Counts[Score]++] = I;
                    if (Counts[0] == Limit) break;
                }
                int Bytes = 0, Returned = 0;
                for (int Score = 0; Score < Ranks && Returned < Limit; ++Score)
                {
                    for (int I = 0; I < Counts[Score] && Returned < Limit; ++I)
                    {
                        string Key = SearchEntries[MatchesByRank[Score * Limit + I]].App.Key;
                        // ApplicationKey is 32 ASCII hex digits. Fail closed
                        // instead of emitting a partial launcher identifier.
                        if (Key.Length != 32 || Destination.Length - Bytes < Key.Length + (Returned == 0 ? 0 : 1)) return 0;
                        if (Returned != 0) Destination[Bytes++] = (byte)'\n';
                        Bytes += Encoding.ASCII.GetBytes(Key.AsSpan(), Destination[Bytes..]);
                        Returned++;
                    }
                }
                return Bytes;
            }
        }

        private static readonly (Environment.SpecialFolder Folder, bool Tree)[] ApplicationFolders =
        [
            (Environment.SpecialFolder.DesktopDirectory, false), (Environment.SpecialFolder.CommonDesktopDirectory, false),
            (Environment.SpecialFolder.StartMenu, true), (Environment.SpecialFolder.CommonStartMenu, true)
        ];

        // Folder callbacks never update a live catalog. The pump coalesces bursts
        // and swaps in a complete snapshot. Each watch lives across reloads.
        private sealed class ApplicationChanges : IDisposable
        {
            private readonly Dictionary<string, FileSystemWatcher> Watches = new(StringComparer.OrdinalIgnoreCase);
            private bool Disposed;
            private readonly List<PreferenceWatch> Registrations = new();
            private long NextCheck;
            private int Dirty;

            public ApplicationChanges()
            {
                // Register on the long-lived UI thread. The actual enumeration
                // and file probes run on the catalog worker.
                foreach (var Hive in new[] { Registry.CurrentUser, Registry.LocalMachine })
                {
                    try
                    {
                        if (Hive.OpenSubKey(AppPaths, false) is not { } Root) continue;
                        var Watch = new PreferenceWatch(Root, true);
                        if (Watch.Arm()) Registrations.Add(Watch);
                        else Watch.Dispose();
                    }
                    catch (Exception Error) when (PreferenceError(Error)) { }
                }
            }

            public bool Pending()
            {
                long Now = Environment.TickCount64;
                if (Now < NextCheck) return false;
                NextCheck = Now + 400;
                bool Reload = Interlocked.Exchange(ref Dirty, 0) != 0;
                for (int I = Registrations.Count - 1; I >= 0; I--)
                {
                    var Watch = Registrations[I];
                    if (!Watch.Signaled()) continue;
                    Reload = true;
                    if (!Watch.Arm()) { Watch.Dispose(); Registrations.RemoveAt(I); }
                }
                return Reload;
            }

            private void Changed(object Sender, FileSystemEventArgs Args) => Interlocked.Exchange(ref Dirty, 1);

            public void Observe(string Root, bool Tree)
            {
                lock (Watches) if (Disposed || Watches.ContainsKey(Root)) return;
                FileSystemWatcher? Watch = null;
                try
                {
                    Watch = new FileSystemWatcher(Root, "*.lnk")
                    {
                        IncludeSubdirectories = Tree,
                        NotifyFilter = NotifyFilters.FileName | NotifyFilters.LastWrite
                    };
                    Watch.Created += Changed;
                    Watch.Changed += Changed;
                    Watch.Deleted += Changed;
                    Watch.Renamed += Changed;
                    Watch.Error += (_, _) => Interlocked.Exchange(ref Dirty, 1);
                    Watch.EnableRaisingEvents = true;
                    lock (Watches) if (!Disposed && Watches.TryAdd(Root, Watch)) Watch = null;
                }
                catch (Exception Error) when (PreferenceError(Error) || Error is ArgumentException) { }
                finally { Watch?.Dispose(); }
            }

            public void Dispose()
            {
                lock (Watches)
                {
                    Disposed = true;
                    foreach (var Watch in Registrations) Watch.Dispose();
                    Registrations.Clear();
                    foreach (var Watch in Watches.Values) Watch.Dispose();
                    Watches.Clear();
                }
            }
        }

        private ApplicationChanges? ProgramChanges;
    }
}
