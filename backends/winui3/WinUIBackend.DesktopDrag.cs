using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using Windows.ApplicationModel.DataTransfer;
using Windows.Storage;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // A drag can pass over a surface without transferring any data.
        // Read a single shell item only when explicitly dropped in an
        // application-defined link region. Do not move or copy the file.
        private sealed class DragTarget(int Owner, Canvas Element)
        {
            public readonly int Id = Owner;
            public readonly Canvas Root = Element;
            public Rect Region;
            public string Hint = "";
            public bool Busy;
        }
        private readonly Dictionary<Canvas, DragTarget> DragTargets = new();
        private Action? DragWake;
        private (int Id, double X, double Y, int Phase)? Motion;
        private readonly Queue<(int Id, string Key)> DroppedApplications = new();

        public void RegisterDrag(nint Runtime, bool Granted, Action Wake)
        {
            const string Service = "DesktopDrag";
            Register(Runtime, Service, "Watch", "(Self: DesktopDrag, Owner: string, Enabled: boolean) -> number", WatchDrag);
            Register(Runtime, Service, "Region",
                "(Self: DesktopDrag, Owner: string, X: number, Y: number, Width: number, Height: number, Caption: string) -> number",
                DropRegion);
            if (Lui_RegisterHostSignal(Runtime, Service, "Motion", "Signal<number, number, number, number>") != 1 ||
                Lui_RegisterHostSignal(Runtime, Service, "Application", "Signal<number, string>") != 1)
                throw new InvalidOperationException("[LUI:DesktopDrag] Signal registration failed");
            if (Granted) DragWake = Wake;
        }

        private int WatchDrag(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || Argument(Args, 1).Type != 1) return 0;
            if (DragWake == null) return 1;
            var (Id, View) = Find(Args);
            if (View?.DropRoot is not Canvas Root) return 1;
            try
            {
                if (Argument(Args, 1).Boolean == 0) RemoveDrag(Id);
                else if (!DragTargets.ContainsKey(Root))
                {
                    Root.AllowDrop = true;
                    DragTargets[Root] = new(Id, Root);
                    Root.DragEnter += DragMotion;
                    Root.DragOver += DragMotion;
                    Root.DragLeave += DragLeave;
                    Root.Drop += ReceiveDrop;
                }
                Output = Result(1);
            }
            catch (Exception) { RemoveDrag(Id); }
            return 1;
        }

        private int DropRegion(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 6 || !Integer(Args, 1, out int X) || !Integer(Args, 2, out int Y) ||
                !Integer(Args, 3, out int W) || !Integer(Args, 4, out int H)) return 0;
            var Caption = Argument(Args, 5);
            if (!ApplicationAccess || Caption.Type != 3 || Caption.TextLength > 256 || X < 0 || Y < 0 || W < 0 || H < 0 ||
                Find(Args).Target?.DropRoot is not Canvas Root || !DragTargets.TryGetValue(Root, out var Area)) return 1;
            Area.Region = new Rect { Left = X, Top = Y, Right = X + W, Bottom = Y + H };
            Area.Hint = Marshal.PtrToStringUTF8(Caption.Text, (int)Caption.TextLength) ?? "";
            Output = Result(1);
            return 1;
        }

        public void StopDrag()
        {
            DragWake = null;
            foreach (var Target in DragTargets.Values.ToArray()) RemoveDrag(Target.Id);
            Motion = null;
            DroppedApplications.Clear();
        }

        private void RemoveDrag(int Id)
        {
            if (DragTargets.Count == 0) return;
            var Item = DragTargets.Values.FirstOrDefault(Entry => Entry.Id == Id);
            if (Item == null) return;
            var Root = Item.Root;
            DragTargets.Remove(Root);
            if (Motion?.Id == Id) Motion = null;
            try
            {
                Root.DragEnter -= DragMotion;
                Root.DragOver -= DragMotion;
                Root.DragLeave -= DragLeave;
                Root.Drop -= ReceiveDrop;
                Root.AllowDrop = false;
            }
            catch (Exception) { /* A native window can be closing. */ }
        }

        private static bool CanDrop(DragTarget Target, DragEventArgs Args, double X, double Y)
        {
            var Area = Target.Region;
            return !Target.Busy && X >= Area.Left && X < Area.Right && Y >= Area.Top && Y < Area.Bottom &&
                (Args.AllowedOperations & DataPackageOperation.Link) != 0;
        }

        private void DragMotion(object Sender, DragEventArgs Args)
        {
            if (DragWake == null || Sender is not Canvas Root || !DragTargets.TryGetValue(Root, out var Target)) return;
            try
            {
                if (!Args.DataView.Contains(StandardDataFormats.StorageItems)) return;
                var Point = Args.GetPosition(Root);
                bool Link = CanDrop(Target, Args, Point.X, Point.Y);
                Args.AcceptedOperation = Link ? DataPackageOperation.Link : DataPackageOperation.None;
                if (Link) Args.DragUIOverride.Caption = Target.Hint;
                Args.Handled = true;
                Motion = (Target.Id, Point.X, Point.Y, 1);
                DragWake();
            }
            catch (Exception) { DragLeave(Sender, Args); }
        }

        private void DragLeave(object Sender, DragEventArgs Args)
        {
            if (DragWake == null || Sender is not Canvas Root || !DragTargets.TryGetValue(Root, out var Target)) return;
            if (Motion is { Phase: 1 } Pending && Pending.Id != Target.Id) return;
            Motion = (Target.Id, 0, 0, 0);
            DragWake();
        }

        private static async Task<ApplicationInfo?> ReadDrop(DataPackageView Data)
        {
            var Items = await Data.GetStorageItemsAsync();
            if (Items.Count != 1 || Items[0] is not StorageFile File) return null;
            var Full = File.Path;
            if (Full.Length is < 4 or > 2048 || !Path.IsPathFullyQualified(Full) || Full[1] != ':') return null;
            if (ProgramPath(Full)) return new ApplicationInfo("", null, Full);
            if (!Full.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase)) return null;
            return await Task.Run(() => DescribeShortcut(Full));
        }

        private async void ReceiveDrop(object Sender, DragEventArgs Args)
        {
            if (DragWake == null || Sender is not Canvas Root || !DragTargets.TryGetValue(Root, out var Target)) return;
            DragLeave(Sender, Args);
            try
            {
                var Point = Args.GetPosition(Root);
                if (!CanDrop(Target, Args, Point.X, Point.Y) || !Args.DataView.Contains(StandardDataFormats.StorageItems)) return;
                Args.AcceptedOperation = DataPackageOperation.None;
                Args.Handled = true;
                var Deferral = Args.GetDeferral();
                Target.Busy = true;
                try
                {
                    var Info = await ReadDrop(Args.DataView);
                    if (DragWake == null || !DragTargets.TryGetValue(Root, out var Saved) ||
                        Saved != Target || DroppedApplications.Count >= 8) return;
                    Launcher? App = null;
                    if (ApplicationAccess && Launchers is { Ready: true } Items && Info != null)
                    {
                        if (Info.AppId != null) Items.Matches.TryGetValue(Info.AppId, out App);
                        if (App == null && Info.Target != null) Items.Matches.TryGetValue(Info.Target, out App);
                    }
                    if (App != null) Args.AcceptedOperation = DataPackageOperation.Link;
                    DroppedApplications.Enqueue((Target.Id, App?.Key ?? ""));
                    DragWake();
                }
                finally { Target.Busy = false; Deferral.Complete(); }
            }
            catch (Exception) { /* The drag source may disappear before completing the transfer. */ }
        }

        public unsafe void PumpDrag(nint Runtime)
        {
            if (DragWake == null) return;
            if (Motion is { } Data)
            {
                Motion = null;
                Value* Input = stackalloc Value[4] { Result(Data.Id), Result(Data.X), Result(Data.Y), Result(Data.Phase) };
                if (Lui_EmitHostSignal(Runtime, "DesktopDrag", "Motion", ref Input[0], 4) != 1) Motion ??= Data;
            }
            if (DroppedApplications.TryDequeue(out var Request) && Windows.ContainsKey(Request.Id))
            {
                Value* Payload = stackalloc Value[2] { Result(Request.Id), ReplyBytes(Encoding.ASCII.GetBytes(Request.Key)) };
                Lui_EmitHostSignal(Runtime, "DesktopDrag", "Application", ref Payload[0], 2);
            }
        }
    }
}
