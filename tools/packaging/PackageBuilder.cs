using Lui.WinUI;
using System.Text.Json;

namespace Lui.Packaging;

internal static class PackageBuilder
{
    internal const string DirectHost = "Lui.Direct2D.Native.exe";
    internal static bool IsDirect2D(string Host) => OperatingSystem.IsWindows() &&
        Path.GetFileName(Host).Equals(DirectHost, StringComparison.OrdinalIgnoreCase);
    // Project content stays beneath Application to reserve the platform host
    // namespace. The native index governs every declared application input.
    public static void StageProject(string Manifest,string HostDirectory,string Output,string Tool,bool Headless=false,
        string? Signature=null,string? PublisherKey=null,bool AllowNative=false,string? Providers=null,bool Direct2D=false)
    {
        Output=Path.GetFullPath(Output); HostDirectory=Path.GetFullPath(HostDirectory);
        if(Directory.Exists(Output) || File.Exists(Output)) throw new InvalidDataException("[LUI:Package] OutputExists");
        bool Linux=OperatingSystem.IsLinux();
        bool Compiled=Signature is not null || PublisherKey is not null;
        if(Direct2D && (Linux || Compiled || Headless)) throw new InvalidDataException("[LUI:Package] Direct2DSourceProjectRequired");
        if(Compiled && (Signature is null || PublisherKey is null || Path.GetExtension(Manifest)!=".lpac"))
            throw new InvalidDataException("[LUI:Package] PublisherTrustRequired");
        string[] NativeProviders=Providers?.Split(',')??[];
        if(NativeProviders.Any(Name=>Name is not ("Crypto" or "Compression" or "SQLite" or "Regex" or "Toml")))
            throw new InvalidDataException("[LUI:Package] ProviderNotQualified");
        if((!Headless && NativeProviders.Length>0) || (Headless && AllowNative)) throw new InvalidDataException("[LUI:Package] InvalidOptions");
        if((System.IO.File.GetAttributes(HostDirectory)&FileAttributes.ReparsePoint)!=0 ||
            !System.IO.File.Exists(Path.Combine(HostDirectory,Direct2D?DirectHost:Headless?(Linux?"bin/LuiHeadlessHost":"LuiHeadlessHost.exe"):(Linux?"bin/lui-gtk":"Lui.WinUI.exe"))) ||
            !System.IO.File.Exists(Path.Combine(HostDirectory,Linux?"lib/libLuiRuntime.so":"LuiRuntime.dll"))) throw new InvalidDataException("[LUI:Package] InvalidHost");
        var Files=SelectHostFiles(HostDirectory,Headless,Direct2D)
            .Where(File=>!File.EndsWith(".pdb",StringComparison.OrdinalIgnoreCase)).OrderBy(File=>File,StringComparer.Ordinal).ToArray();
        HashSet<string> Names=new(StringComparer.OrdinalIgnoreCase);
        foreach(string File in Files) {
            string Relative=Path.GetRelativePath(HostDirectory,File);
            if(!Names.Add(Relative) || Relative.Equals("Start-LUI.cmd",StringComparison.OrdinalIgnoreCase) || Relative.Equals("Start-LUI.sh",StringComparison.OrdinalIgnoreCase) || Relative.StartsWith("Application",StringComparison.OrdinalIgnoreCase) ||
                (System.IO.File.GetAttributes(File)&FileAttributes.ReparsePoint)!=0) throw new InvalidDataException("[LUI:Package] HostCollision");
            string Current=Path.GetDirectoryName(File)!;
            while(Current!=HostDirectory) {if((System.IO.File.GetAttributes(Current)&FileAttributes.ReparsePoint)!=0) throw new InvalidDataException("[LUI:Package] LinkedPath"); Current=Path.GetDirectoryName(Current)!;}
        }
        string Final=Output;
        Output=Final+".incoming-"+Guid.NewGuid().ToString("N");
        Directory.CreateDirectory(Output);
        try {
        // A native staging child performs captured-content creation/validation.
        System.Diagnostics.ProcessStartInfo Start=new(Tool){UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};
        string[] PrepareArgs;
        if(Compiled) {
            string Application=Path.Combine(Output,"Application");Directory.CreateDirectory(Application);
            File.Copy(Path.GetFullPath(Manifest),Path.Combine(Application,"App.lpac"));
            File.Copy(Path.GetFullPath(Signature!),Path.Combine(Application,"App.lpac.sig"));
            File.Copy(Path.GetFullPath(PublisherKey!),Path.Combine(Application,"Publisher.pem"));
            PrepareArgs=["--verify-application",Path.Combine(Application,"App.lpac"),Path.Combine(Application,"App.lpac.sig"),Path.Combine(Application,"Publisher.pem")];
        } else PrepareArgs=["--stage",Path.GetFullPath(Manifest),Path.Combine(Output,"Application")];
        foreach(string Arg in PrepareArgs) Start.ArgumentList.Add(Arg);
        using var Child=System.Diagnostics.Process.Start(Start)??throw new IOException("[LUI:Package] ToolFailed");
        static async Task ReadBounded(StreamReader Reader) {
            char[] Buffer=new char[1024]; int Total=0, Count;
            while((Count=await Reader.ReadAsync(Buffer))!=0) {Total+=Count; if(Total>4096) throw new InvalidDataException("[LUI:Package] ToolFailed");}
        }
        try {
            Task.WhenAll(ReadBounded(Child.StandardOutput),ReadBounded(Child.StandardError),Child.WaitForExitAsync())
                .WaitAsync(TimeSpan.FromSeconds(60)).GetAwaiter().GetResult();
            if(Child.ExitCode!=0) throw new InvalidDataException("[LUI:Package] PreparationFailed");
        } catch(TimeoutException) {throw new InvalidDataException("[LUI:Package] LimitExceeded");}
        finally {if(!Child.HasExited) Child.Kill(true); Child.WaitForExit();}
        foreach(string File in Files) {string Target=Path.Combine(Output,Path.GetRelativePath(HostDirectory,File)); Directory.CreateDirectory(Path.GetDirectoryName(Target)!); System.IO.File.Copy(File,Target,false);}
        if(Compiled) {
            string NativeArguments=Headless?string.Concat(NativeProviders.Select(Name=>" --provider "+Name)):(AllowNative?" --allow-native":"");
            if(Linux) {
                string Launcher=Path.Combine(Output,"Start-LUI.sh");
                File.WriteAllText(Launcher,"#!/bin/sh\nset -eu\nRoot=$(CDPATH= cd -- \"$(dirname -- \"$0\")\" && pwd)\nexec \"$Root/bin/"+(Headless?"LuiHeadlessHost":"lui-gtk")+"\" --package \"$Root/Application/App.lpac\" --signature \"$Root/Application/App.lpac.sig\" --publisher-key \"$Root/Application/Publisher.pem\""+NativeArguments+" \"$@\"\n");
                File.SetUnixFileMode(Launcher,UnixFileMode.UserRead|UnixFileMode.UserWrite|UnixFileMode.UserExecute|UnixFileMode.GroupRead|UnixFileMode.GroupExecute|UnixFileMode.OtherRead|UnixFileMode.OtherExecute);
            } else File.WriteAllText(Path.Combine(Output,"Start-LUI.cmd"),"@echo off\r\n\"%~dp0"+(Headless?"LuiHeadlessHost.exe":"Lui.WinUI.exe")+"\" --package \"%~dp0Application\\App.lpac\" --signature \"%~dp0Application\\App.lpac.sig\" --publisher-key \"%~dp0Application\\Publisher.pem\""+NativeArguments+" %*\r\n");
        } else if(Headless && !Linux) {
            File.Move(Path.Combine(Output,"LuiHeadlessHost.exe"),Path.Combine(Output,"Start-LUI.exe"));
        } else if(Linux) {
            string Launcher=Path.Combine(Output,"Start-LUI.sh");
            System.IO.File.WriteAllText(Launcher,"#!/bin/sh\nset -eu\nRoot=$(CDPATH= cd -- \"$(dirname -- \"$0\")\" && pwd)\nexec \"$Root/bin/"+(Headless?"LuiHeadlessHost":"lui-gtk")+"\" --project \"$Root/Application/lui.json\" \"$@\"\n");
            System.IO.File.SetUnixFileMode(Launcher,UnixFileMode.UserRead|UnixFileMode.UserWrite|UnixFileMode.UserExecute|UnixFileMode.GroupRead|UnixFileMode.GroupExecute|UnixFileMode.OtherRead|UnixFileMode.OtherExecute);
        } else System.IO.File.WriteAllText(Path.Combine(Output,"Start-LUI.cmd"),"@echo off\r\n\"%~dp0"+(Direct2D?DirectHost:"Lui.WinUI.exe")+"\" --project \"%~dp0Application\\lui.json\" %*\r\n");
        Directory.Move(Output,Final);
        } finally { if(Directory.Exists(Output)) Directory.Delete(Output,true); }
    }
    private static IEnumerable<string> SelectHostFiles(string Root,bool Headless=false,bool Direct2D=false)
    {
        string Index=Path.Combine(Root,"HostFiles.json");
        if (!File.Exists(Index)) {
            if (Headless) throw new InvalidDataException("[LUI:Package] MissingHeadlessInventory");
            if (Direct2D) throw new InvalidDataException("[LUI:Package] MissingDesktopInventory");
            return GetHostFiles(Root);
        }
        if ((File.GetAttributes(Index)&FileAttributes.ReparsePoint)!=0 || new FileInfo(Index).Length>4*1024*1024)
            throw new InvalidDataException("[LUI:Package] InvalidHostInventory");
        using JsonDocument Document=JsonDocument.Parse(File.ReadAllBytes(Index));
        string Profile=Direct2D?"Direct2D":Headless?"Headless":"Desktop";
        if (!Document.RootElement.TryGetProperty(Profile,out var Entries))
            throw new InvalidDataException("[LUI:Package] MissingHostInventory");
        if (Entries.ValueKind!=JsonValueKind.Array || Entries.GetArrayLength()>20000)
            throw new InvalidDataException("[LUI:Package] InvalidHostInventory");
        var Available=GetHostFiles(Root).ToDictionary(F=>Path.GetRelativePath(Root,F).Replace(Path.DirectorySeparatorChar,'/'),StringComparer.Ordinal);
        var Selected=new HashSet<string>(StringComparer.Ordinal);
        foreach(var Member in Entries.EnumerateArray()) {
            string Name=Member.GetString()??"";
            if(Name=="HostFiles.json" || !Available.ContainsKey(Name) || !Selected.Add(Name))
                throw new InvalidDataException("[LUI:Package] InvalidHostInventory");
        }
        bool Linux=OperatingSystem.IsLinux();
        string Entry=Direct2D?DirectHost:Headless?(Linux?"bin/LuiHeadlessHost":"LuiHeadlessHost.exe"):(Linux?"bin/lui-gtk":"Lui.WinUI.exe");
        if(Direct2D && !Selected.Contains("LuiDirect2D.dll"))
            throw new InvalidDataException("[LUI:Package] IncompleteHostInventory");
        if (!Selected.Contains(Entry) || !Selected.Contains(Linux?"lib/libLuiRuntime.so":"LuiRuntime.dll"))
            throw new InvalidDataException("[LUI:Package] IncompleteHostInventory");
        return Selected.OrderBy(N=>N,StringComparer.Ordinal).Select(N=>Available[N]).ToArray();
    }
    private static IEnumerable<string> GetHostFiles(string Root)
    {
        Stack<string> Pending=new(); Pending.Push(Root);
        while(Pending.Count!=0) {
            string DirectoryPath=Pending.Pop();
            foreach(string Entry in Directory.EnumerateFileSystemEntries(DirectoryPath)) {
                FileAttributes Attributes=System.IO.File.GetAttributes(Entry);
                // Inspect links before recursion, including links to directories.
                if((Attributes&FileAttributes.ReparsePoint)!=0) throw new InvalidDataException("[LUI:Package] LinkedPath");
                if((Attributes&FileAttributes.Directory)!=0) Pending.Push(Entry); else yield return Entry;
            }
        }
    }
    public static void Stage(string ManifestPathValue, string HostDirectoryValue,
        string OutputDirectoryValue, string? ExtensionDirectoryValue)
    {
        AppManifest Manifest = AppManifest.Load(ManifestPathValue);
        string ManifestPath = Path.GetFullPath(ManifestPathValue);
        string HostDirectory = Path.GetFullPath(HostDirectoryValue);
        string OutputDirectory = Path.GetFullPath(OutputDirectoryValue);
        string ExtensionDirectory = ExtensionDirectoryValue is null
            ? Path.GetDirectoryName(ManifestPath)!
            : Path.GetFullPath(ExtensionDirectoryValue);
        if (!File.Exists(Path.Combine(HostDirectory, "Lui.WinUI.exe")) ||
            !File.Exists(Path.Combine(HostDirectory, "LuiRuntime.dll")))
            throw new InvalidDataException("Published Windows host and native runtime are required");
        if (Directory.Exists(OutputDirectory) && Directory.EnumerateFileSystemEntries(OutputDirectory).Any())
            throw new InvalidDataException("Package output directory must be empty");

        List<(string Source, string Relative)> Files = new();
        foreach (string HostFile in SelectHostFiles(HostDirectory))
        {
            if (Path.GetExtension(HostFile).Equals(".pdb", StringComparison.OrdinalIgnoreCase)) continue;
            Files.Add((HostFile, Path.GetRelativePath(HostDirectory, HostFile)));
        }
        Files.Add((ManifestPath, Path.GetFileName(ManifestPath)));
        Files.Add((Manifest.ScriptPath, Path.GetRelativePath(Path.GetDirectoryName(ManifestPath)!, Manifest.ScriptPath)));
        foreach (KeyValuePair<string, string> Asset in Manifest.AssetPaths)
            Files.Add((Asset.Value, Asset.Key));
        foreach (string ExtensionPath in Manifest.ExtensionPaths)
        {
            string ExtensionFile = Path.Combine(ExtensionDirectory, Path.GetFileName(ExtensionPath));
            if (!File.Exists(ExtensionFile) ||
                (File.GetAttributes(ExtensionFile) & FileAttributes.ReparsePoint) != 0)
                throw new InvalidDataException("Declared extension is missing or linked: " + Path.GetFileName(ExtensionPath));
            Files.Add((ExtensionFile, Path.GetFileName(ExtensionPath)));
        }
        HashSet<string> Names = new(StringComparer.OrdinalIgnoreCase);
        foreach ((string Source, string Relative) in Files)
        {
            if (!Names.Add(Relative) || Path.IsPathRooted(Relative) || Relative == ".." ||
                Relative.StartsWith(".." + Path.DirectorySeparatorChar, StringComparison.Ordinal))
                throw new InvalidDataException("Package file collision or path escape: " + Relative);
        }
        Directory.CreateDirectory(OutputDirectory);
        foreach ((string Source, string Relative) in Files)
        {
            string Target = Path.Combine(OutputDirectory, Relative);
            Directory.CreateDirectory(Path.GetDirectoryName(Target)!);
            File.Copy(Source, Target, overwrite: false);
        }
        Console.WriteLine($"[LUI:Package] Staged {Files.Count} files at {OutputDirectory}");
    }
}
