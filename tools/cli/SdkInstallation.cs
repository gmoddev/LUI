using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace Lui.Cli;

// This resolver is also consumed by the editor through `doctor --format json`.
internal sealed class SdkInstallation
{
    internal string Root { get; }
    internal string Version { get; }
    internal string Target { get; }
    internal string Digest { get; }
    internal Dictionary<string, string> Components { get; } = new(StringComparer.Ordinal);
    private readonly Dictionary<string,string> ExampleInventory = new(StringComparer.Ordinal);
    private readonly bool HasDirect2D;
    private static readonly string[] Names = ["Cli", "Checker", "Definitions", "Runtime", "PreviewHost", "NativeHost", "ProjectTool"];

    private SdkInstallation(string DirectoryPath)
    {
        Root = Path.GetFullPath(DirectoryPath);
        byte[] Bytes = Read(Path.Combine(Root, "SdkManifest.json"));
        Digest = Hash(Bytes);
        using JsonDocument Document = JsonDocument.Parse(Bytes, new JsonDocumentOptions { MaxDepth = 8 });
        JsonElement Data = Document.RootElement;
        Fields(Data, "SchemaVersion", "SdkVersion", "Target", "Components", "Files");
        if (Data.GetProperty("SchemaVersion").GetInt32() != 1) throw Invalid("UnsupportedSchema");
        Version = Data.GetProperty("SdkVersion").GetString() ?? "";
        Target = Data.GetProperty("Target").GetString() ?? "";
        if (!Regex.IsMatch(Version, @"^[0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9.-]+)?$")) throw Invalid("InvalidVersion");
        string Platform = OperatingSystem.IsWindows() ? "WindowsX64" : OperatingSystem.IsLinux() ? "LinuxX64" : "Unsupported";
        if (Target != Platform || RuntimeInformation.ProcessArchitecture != Architecture.X64) throw Invalid("UnsupportedTarget");
        JsonElement Files = Data.GetProperty("Files");
        if (Files.ValueKind != JsonValueKind.Object) throw Invalid("InvalidInventory");
        Dictionary<string, string> Inventory = new(StringComparer.OrdinalIgnoreCase);
        foreach (JsonProperty File in Files.EnumerateObject())
        {
            string Expected = File.Value.GetString() ?? "";
            if (Inventory.Count >= 20000 || !Inventory.TryAdd(File.Name, Expected) || !Regex.IsMatch(Expected, "^[0-9a-f]{64}$"))
                throw Invalid("InvalidInventory");
            string FilePath = GetPath(File.Name);
            using FileStream Stream = System.IO.File.OpenRead(FilePath);
            if (Stream.Length > 1024L * 1024 * 1024 || Hash(Stream) != Expected) throw Invalid("ComponentMismatch");
            if(File.Name.StartsWith("Examples/",StringComparison.Ordinal)) ExampleInventory.Add(File.Name,Expected);
        }
        JsonElement Parts = Data.GetProperty("Components");
        HasDirect2D = Inventory.ContainsKey("Cli/Lui.Direct2D.Native.exe") && Inventory.ContainsKey("Cli/LuiDirect2D.dll");
        string[] ComponentNames = Version is "0.1.0-preview.1" or "0.1.0-preview.2" or "0.1.0-preview.2b" ? Names : [..Names, "HeadlessHost"];
        Fields(Parts, ComponentNames);
        foreach (string Name in ComponentNames)
        {
            string Relative = Parts.GetProperty(Name).GetString() ?? "";
            if (!Inventory.ContainsKey(Relative)) throw Invalid("UnlistedComponent");
            Components.Add(Name, GetPath(Relative));
        }
    }

    internal static SdkInstallation? Resolve(string? Selected, string? Manifest, bool Required = false)
    {
        string? DirectoryPath = Selected ?? Environment.GetEnvironmentVariable("LUI_SDK");
        if (string.IsNullOrEmpty(DirectoryPath))
        {
            foreach (string Candidate in new[] { AppContext.BaseDirectory, Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..")) })
                if (File.Exists(Path.Combine(Candidate, "SdkManifest.json"))) { DirectoryPath = Candidate; break; }
        }
        string? Pin = Manifest is null ? null : Path.Combine(Path.GetDirectoryName(Path.GetFullPath(Manifest))!, "LuiToolchain.json");
        if (string.IsNullOrEmpty(DirectoryPath))
        {
            if (Required || (Pin is not null && File.Exists(Pin))) throw Invalid("SdkRequired: choose the project's SDK with --sdk or LUI_SDK");
            return null;
        }
        SdkInstallation Installation = new(DirectoryPath);
        if (Pin is not null && File.Exists(Pin))
        {
            using JsonDocument Document = JsonDocument.Parse(Read(Pin));
            JsonElement Data = Document.RootElement;
            Fields(Data, "SchemaVersion", "SdkVersion", "SdkManifestSha256");
            if (Data.GetProperty("SchemaVersion").GetInt32() != 1 || Data.GetProperty("SdkVersion").GetString() != Installation.Version ||
                Data.GetProperty("SdkManifestSha256").GetString() != Installation.Digest) throw Invalid("PinnedSdkMismatch: select the exact SDK recorded in LuiToolchain.json");
        }
        return Installation;
    }

    internal void Configure(Dictionary<string, string> Options, string Command)
    {
        void Component(string Option, string Name)
        {
            string Expected = Components[Name];
            if (Options.TryGetValue(Option, out string? Override) && !Path.GetFullPath(Override).Equals(Expected,
                OperatingSystem.IsWindows() ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal)) throw Invalid("ComponentOverrideMismatch");
            Options[Option] = Expected;
        }
        if (Command == "check")
        {
            if (Options.GetValueOrDefault("--mode") == "syntax") Component("--runtime", "Runtime");
            else { Component("--checker", "Checker"); Component("--definitions", "Definitions"); }
        }
        if (Command is "run" or "build")
        {
            if (Options.GetValueOrDefault("--mode") == "headless")
            {
                if (!Components.ContainsKey("HeadlessHost")) throw Invalid("HeadlessUnavailable: select a candidate SDK with a headless host");
                Component("--host", "HeadlessHost");
            }
            else if (!(Command == "build" && Options.GetValueOrDefault("--format") == "lpac"))
            {
                if (!Options.Remove("--backend", out var Backend)) Component("--host", "NativeHost");
                else {
                    if (!OperatingSystem.IsWindows() || Options.ContainsKey("--host") || Options.GetValueOrDefault("--mode") != "project")
                        throw Invalid("BackendRequiresWindowsProject");
                    if (Backend == "direct2d" && HasDirect2D)
                        Options["--host"] = GetPath("Cli/Lui.Direct2D.Native.exe");
                    else if (Backend == "winui" && Path.GetFileName(Components["NativeHost"]) == "Lui.WinUI.exe")
                        Component("--host", "NativeHost");
                    else throw Invalid("BackendUnavailable: select direct2d or install the WinUI profile");
                }
            }
        }
        if (Command == "preview") { Component("--host", "PreviewHost"); Component("--runtime", "Runtime"); }
        if (Command is "stage" or "verify" or "inspect" or "sign" ||
            (Command == "build" && (Options.GetValueOrDefault("--format") == "lpac" || Options.GetValueOrDefault("--mode") is ("project" or "headless")))) Component("--project-tool", "ProjectTool");
    }

    internal object Describe() => new { SchemaVersion = 1, Status = "Ready", SdkVersion = Version, Target, SdkManifestSha256 = Digest, SdkRoot = Root, Components,
        Integrity = "LocalConsistencyOnly" };

    internal void WritePin(string DirectoryPath) => File.WriteAllText(Path.Combine(DirectoryPath, "LuiToolchain.json"),
        JsonSerializer.Serialize(new { SchemaVersion = 1, SdkVersion = Version, SdkManifestSha256 = Digest }, new JsonSerializerOptions { WriteIndented = true }) + "\n");

    internal void CopyExample(string Name,string Destination)
    {
        if (Name is not ("commands" or "workbench" or "spec-cli" or "parallel-data" or "ffi-platform" or "ffi-sqlite" or "ffi-callback" or "ffi-workbench" or "ffi-isolated"))
            throw Invalid("UnknownTemplate: choose basic, commands, workbench, spec-cli, parallel-data, ffi-platform, ffi-sqlite, ffi-callback, ffi-workbench or ffi-isolated");
        string Prefix="Examples/"+Name+"/";
        Dictionary<string,byte[]> Captured=new(StringComparer.Ordinal);
        foreach(var Item in ExampleInventory.Where(Item=>Item.Key.StartsWith(Prefix,StringComparison.Ordinal)))
        {
            byte[] Bytes=Read(GetPath(Item.Key));
            if(Hash(Bytes)!=Item.Value) throw Invalid("ComponentMismatch");
            Captured.Add(Item.Key[Prefix.Length..],Bytes);
        }
        if(!Captured.ContainsKey("lui.json") || !Captured.ContainsKey("Src/Main.luau"))
            throw Invalid("TemplateUnavailable: select an SDK containing this example");
        Directory.CreateDirectory(Destination);
        foreach(var Item in Captured)
        {
            string Target=Path.Combine(Destination,Item.Key.Replace('/',Path.DirectorySeparatorChar));
            Directory.CreateDirectory(Path.GetDirectoryName(Target)!); File.WriteAllBytes(Target,Item.Value);
        }
        WritePin(Destination);
    }

    private string GetPath(string Relative)
    {
        if (string.IsNullOrEmpty(Relative) || Relative.Contains('\\') || Relative.Contains(':') || Relative.StartsWith('/') ||
            Relative.Split('/').Any(Part => Part is "" or "." or ".." || Part.EndsWith('.') || Part.EndsWith(' '))) throw Invalid("InvalidPath");
        string FilePath = Path.Combine(Root, Relative.Replace('/', Path.DirectorySeparatorChar));
        for (string? Current = FilePath; Current is not null; Current = Path.GetDirectoryName(Current))
        {
            if ((File.GetAttributes(Current) & FileAttributes.ReparsePoint) != 0) throw Invalid("LinkNotAllowed");
        }
        return FilePath;
    }

    private static byte[] Read(string FilePath)
    {
        FileInfo Info = new(FilePath);
        if (Info.Length > 4 * 1024 * 1024 || (Info.Attributes & FileAttributes.ReparsePoint) != 0) throw Invalid("InvalidMetadata");
        return File.ReadAllBytes(FilePath);
    }

    private static void Fields(JsonElement Data, params string[] Expected)
    {
        if (Data.ValueKind != JsonValueKind.Object) throw Invalid("InvalidMetadata");
        HashSet<string> Seen = new(StringComparer.Ordinal);
        foreach (JsonProperty Item in Data.EnumerateObject()) if (!Expected.Contains(Item.Name, StringComparer.Ordinal) || !Seen.Add(Item.Name)) throw Invalid("InvalidMetadata");
        if (Seen.Count != Expected.Length) throw Invalid("InvalidMetadata");
    }

    private static string Hash(byte[] Bytes) => Convert.ToHexString(SHA256.HashData(Bytes)).ToLowerInvariant();
    private static string Hash(Stream Stream) => Convert.ToHexString(SHA256.HashData(Stream)).ToLowerInvariant();
    private static InvalidDataException Invalid(string Code) => new("[LUI:SDK] " + Code);
}
