using System.Diagnostics;
using System.Text.Json;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;

namespace Lui.WinUI;

internal sealed partial class WinUIBackend
{
    // Private bounded native projection fixture; no global input or desktop switch.
    internal async Task<bool> RunPackageQualificationAsync(string Report, long Started, bool Compiled)
    {
        Exception? Failure = null;
        bool NativeWindow = false, NativeButton = false, Activated = false, ImageLoaded = false;
        Dictionary<string,string> LoadedModules=new(StringComparer.OrdinalIgnoreCase);
        bool BundledRuntime=false;
        try
        {
            for(int Attempt=0;Attempt<60;++Attempt) {
                await Task.Delay(50); Pump();
                NativeWindow=Views.Values.Any(View=>View.Window is not null && View.IsAlive);
                ImageLoaded=Views.Values.Any(View=>View.ImageResource?.Bitmap is {PixelWidth: >0,PixelHeight: >0});
                if(NativeWindow && ImageLoaded) break;
            }
            var Button=Views.Values.Select(View=>View.Content??View.Element).OfType<Button>().FirstOrDefault();
            NativeButton=Button is not null;
            if(Button is not null) {
                var Peer=new ButtonAutomationPeer(Button);
                if(Peer.GetPattern(PatternInterface.Invoke) is IInvokeProvider Invoke) Invoke.Invoke();
                await Task.Delay(100);Pump();
                Activated=Button.Content?.ToString()=="Activated";
            }
            string[] Required=["coreclr.dll","Microsoft.UI.Xaml.dll","LuiRuntime.dll","vcruntime140.dll","msvcp140.dll"];
            using var Process=System.Diagnostics.Process.GetCurrentProcess();
            foreach(ProcessModule Module in Process.Modules)
                if(Required.Contains(Module.ModuleName,StringComparer.OrdinalIgnoreCase)) LoadedModules[Module.ModuleName]=Module.FileName;
            BundledRuntime=Required.All(Name=>LoadedModules.TryGetValue(Name,out string? File) &&
                Path.GetRelativePath(AppContext.BaseDirectory,File) is string Relative && !Path.IsPathRooted(Relative) &&
                Relative!=".." && !Relative.StartsWith(".."+Path.DirectorySeparatorChar,StringComparison.Ordinal));
        }
        catch(Exception Error) { Failure=Error; }
        bool Passed=Failure is null && NativeWindow && NativeButton && Activated && ImageLoaded && BundledRuntime;
        File.WriteAllText(Path.GetFullPath(Report),JsonSerializer.Serialize(new {
            SchemaVersion=1,Passed,Compiled,NativeWindow,NativeButton,Activated,ImageLoaded,
            BundledRuntime,LoadedModules,
            StartupToReadyMilliseconds=Stopwatch.GetElapsedTime(Started).TotalMilliseconds,
            Framework=System.Runtime.InteropServices.RuntimeInformation.FrameworkDescription,
            Failure=Failure?.GetType().Name,
            Scope="Actual WinUI windows/widgets, decoded package resource and automation-peer invocation; no global input, desktop switch, physical-display/AT or DPI claim"
        },new JsonSerializerOptions{WriteIndented=true}));
        return Passed;
    }
}
