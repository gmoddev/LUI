using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text.Json;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media.Imaging;
using Windows.Graphics.Imaging;
using Windows.Storage.Streams;
using System.Runtime.InteropServices.WindowsRuntime;

namespace Lui.WinUI;
internal sealed partial class WinUIBackend
{
    // Opt-in worker fixture, never part of ordinary application startup. Captures
    // real native XAML pixels; this is not an inspector/recording-backend image.
    public async Task<bool> RunAppearanceQualificationAsync(string ReportPath, bool LegacyOnly)
    {
        var Started=Stopwatch.StartNew();var Captures=new List<object>();
        try {
            var Root=Views.Values.First(View=>View.Window is not null).Container!;
            for(int Index=0;Index<200&&!Root.IsLoaded;Index++) {Pump();await Task.Delay(16);}
            if(!Root.IsLoaded) throw new InvalidOperationException("AppearanceNotLoaded");
            await Task.Delay(150);Pump();Root.UpdateLayout();
            string DirectoryPath=Path.GetDirectoryName(Path.GetFullPath(ReportPath))!;Directory.CreateDirectory(DirectoryPath);
            void Script(string Source) {
                if(Native.Lui_RunScript(Runtime,Source,"AppearanceQualification")!=1) throw new InvalidOperationException("AppearanceScriptFailed");
                Pump();
            }
            async Task Capture(string Name) {
                Root.UpdateLayout();await Task.Delay(60);Pump();
                var Bitmap=new RenderTargetBitmap();await Bitmap.RenderAsync(Root);
                var Buffer=await Bitmap.GetPixelsAsync();byte[] Pixels=Buffer.ToArray();
                if(Bitmap.PixelWidth<=0 || Bitmap.PixelHeight<=0 || Pixels.Length==0 || Pixels.Distinct().Take(8).Count()<8)
                    throw new InvalidOperationException("AppearanceBlankCapture");
                string ImagePath=Path.Combine(DirectoryPath,Name+".png");
                using var Memory=new InMemoryRandomAccessStream();
                var Encoder=await BitmapEncoder.CreateAsync(BitmapEncoder.PngEncoderId,Memory);
                Encoder.SetPixelData(BitmapPixelFormat.Bgra8,BitmapAlphaMode.Premultiplied,
                    (uint)Bitmap.PixelWidth,(uint)Bitmap.PixelHeight,96,96,Pixels);
                await Encoder.FlushAsync();Memory.Seek(0);
                using var Reader=new DataReader(Memory);await Reader.LoadAsync((uint)Memory.Size);
                byte[] Encoded=new byte[(int)Memory.Size];Reader.ReadBytes(Encoded);File.WriteAllBytes(ImagePath,Encoded);
                Captures.Add(new{Name,Bitmap.PixelWidth,Bitmap.PixelHeight,Sha256=Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(Encoded))});
            }
            await Capture(LegacyOnly?"Legacy":"Initial");
            int Created=Views.Count;
            var Input=Views.Values.Select(View=>View.Content??View.Element).OfType<TextBox>().FirstOrDefault();
            bool FocusAdmitted=Input is not null && Input.Focus(FocusState.Programmatic);
            if(Input is not null) Input.Select(1,3);
            string? Text=Input?.Text;int Selection=Input?.SelectionStart??0,Length=Input?.SelectionLength??0;
            var Samples=new List<double>();
            var LegacySamples=new List<double>();
            for(int Index=0;Index<201;Index++) {
                long At=Stopwatch.GetTimestamp();
                Script("local W=app:GetService('WindowService'):GetWindows()[1];for _, V in W:GetDescendants() do if V.ClassName=='TextButton' then V.TextSize="+(Index%2==0?"14":"16")+";break end end;W.Size=UDim2.fromOffset("+(Index%2==0?"780":"900")+",760)");
                if(Index>0) LegacySamples.Add(Stopwatch.GetElapsedTime(At).TotalMilliseconds);
            }
            if(!LegacyOnly) {
                for(int Index=0;Index<32;Index++) {
                    long At=Stopwatch.GetTimestamp();
                    Script("local W=app:GetService('WindowService'):GetWindows()[1];W.AppearanceProfile='"+(Index%2==0?"Native":"Portable")+"';W.ColorMode='"+(Index%2==0?"Light":"Dark")+"'");
                    Samples.Add(Stopwatch.GetElapsedTime(At).TotalMilliseconds);
                    if(Views.Count!=Created || Input is not null && (!Views.Values.Any(View=>ReferenceEquals(View.Content??View.Element,Input)) || Input.Text!=Text || Input.SelectionStart!=Selection || Input.SelectionLength!=Length))
                        throw new InvalidOperationException("AppearanceIdentityOrEditState");
                    if(FocusAdmitted && !ReferenceEquals(FocusManager.GetFocusedElement(Root.XamlRoot),Input)) throw new InvalidOperationException("AppearanceFocusLost");
                }
                foreach(string Profile in new[]{"Native","Portable"}) foreach(string Mode in new[]{"Light","Dark"}) {
                    Script($"local W=app:GetService('WindowService'):GetWindows()[1];W.AppearanceProfile='{Profile}';W.ColorMode='{Mode}'");
                    await Capture(Profile+Mode);
                }
            }
            var Process=System.Diagnostics.Process.GetCurrentProcess();
            File.WriteAllText(ReportPath,JsonSerializer.Serialize(new {Scope="NativeXamlRenderTarget",LegacyOnly,
                Os=Environment.OSVersion.VersionString,RuntimeVersion=Environment.Version.ToString(),
                FirstCaptureAndChecksMs=Started.Elapsed.TotalMilliseconds,Captures,MutationSamplesMs=Samples,
                FixtureSha256=Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(File.ReadAllBytes(Environment.GetCommandLineArgs()[2]))),
                LegacyMutationSamplesMs=LegacySamples,
                Controls=Views.Count,FocusAdmitted,WorkingSetBytes=Process.WorkingSet64,PrivateBytes=Process.PrivateMemorySize64,
                Limitations=new[]{"No physical scanout latency, IME candidate or human screen-reader qualification.","Native XAML capture excludes OS title bar.","Physical pointer/keyboard input is not simulated."}}));
            return true;
        } catch(Exception Error) {
            LuiDiagnostics.Error("AppearanceQualification",Error.GetType().Name);
            File.WriteAllText(ReportPath,JsonSerializer.Serialize(new{Scope="NativeXamlRenderTarget",Failed=true,Code=Error.GetType().Name,Detail=Error.Message}));return false;
        }
    }
}
