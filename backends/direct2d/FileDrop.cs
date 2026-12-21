using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Text;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // OLE supplies screen coordinates and an optional CF_HDROP data object.
        // Inspect one file only on an explicit link drop in a registered region.
        [ComVisible(true), Guid("00000122-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface ITarget
        {
            [PreserveSig] int DragEnter([MarshalAs(UnmanagedType.Interface)] IDataObject Data, uint Keys, long Screen, ref uint Effect);
            [PreserveSig] int DragOver(uint Keys, long Screen, ref uint Effect);
            [PreserveSig] int DragLeave();
            [PreserveSig] int Drop([MarshalAs(UnmanagedType.Interface)] IDataObject Data, uint Keys, long Screen, ref uint Effect);
        }

        [DllImport("ole32")] private static extern int RegisterDragDrop(nint Handle, [MarshalAs(UnmanagedType.Interface)] ITarget Target);
        [DllImport("ole32")] private static extern int RevokeDragDrop(nint Handle);
        [DllImport("ole32")] private static extern void ReleaseStgMedium(ref STGMEDIUM Medium);
        [DllImport("shell32", EntryPoint="DragQueryFileW", CharSet=CharSet.Unicode)]
        private static extern uint QueryFile(nint Files, uint Index, StringBuilder? Buffer, uint Size);
        [DllImport("user32")] private static extern bool ScreenToClient(nint Handle, ref Point P);

        [ComVisible(true), ClassInterface(ClassInterfaceType.None)]
        private sealed class DragTarget(DesktopMetrics Owner, int Id, nint Window) : ITarget
        {
            public nint Handle => Window;
            public Rect Region;
            private bool Files;
            private static FORMATETC Format => new() { cfFormat=15, tymed=TYMED.TYMED_HGLOBAL,
                dwAspect=DVASPECT.DVASPECT_CONTENT, lindex=-1 };

            public int DragEnter(IDataObject Data, uint Keys, long Screen, ref uint Effect)
            {
                var Spec = Format;
                try { Files=Data.QueryGetData(ref Spec)==0; }
                catch (Exception) { Files=false; }
                return DragOver(Keys, Screen, ref Effect);
            }

            public int DragOver(uint Keys, long Screen, ref uint Effect)
            {
                uint Allowed=Effect;
                Effect=0;
                if (!Files || Owner.DragWake == null) return 0;
                Point P = new() { X=(int)Screen, Y=(int)(Screen>>32) };
                if (!ScreenToClient(Window,ref P)) return 0;
                double Scale=GetDpiForWindow(Window)/96.0;
                if (Scale<=0) return 0;
                double X=P.X/Scale, Y=P.Y/Scale;
                Owner.Motion=(Id,X,Y,1);
                if (X>=Region.Left && X<Region.Right && Y>=Region.Top && Y<Region.Bottom) Effect=Allowed&4;
                Owner.DragWake();
                return 0;
            }

            public int DragLeave()
            {
                if (Files && Owner.DragWake != null)
                {
                    Owner.Motion=(Id,0,0,0);
                    Owner.DragWake();
                }
                Files=false;
                return 0;
            }

            public int Drop(IDataObject Data, uint Keys, long Screen, ref uint Effect)
            {
                DragOver(Keys,Screen,ref Effect);
                DragLeave();
                if (Effect!=4) return 0;
                Effect=0;
                if (!Owner.ApplicationAccess || Owner.DroppedApplications.Count>=8) return 0;
                try
                {
                    var Spec=Format;
                    Data.GetData(ref Spec,out var Medium);
                    string PathName;
                    try
                    {
                        if (Medium.tymed!=TYMED.TYMED_HGLOBAL || QueryFile(Medium.unionmember,uint.MaxValue,null,0)!=1) return 0;
                        var Name=new StringBuilder(2049);
                        if (QueryFile(Medium.unionmember,0,null,0) is <4 or >2048 ||
                            QueryFile(Medium.unionmember,0,Name,2049)==0) return 0;
                        PathName=Name.ToString();
                    }
                    finally { ReleaseStgMedium(ref Medium); }
                    if (!Path.IsPathFullyQualified(PathName) || PathName[1]!=':') return 0;
                    ApplicationInfo? Info = ProgramPath(PathName) ? new("",null,PathName) :
                        PathName.EndsWith(".lnk",StringComparison.OrdinalIgnoreCase) ? DescribeShortcut(PathName) : null;
                    Launcher? App=null;
                    if (Owner.Launchers is { Ready:true } Catalog && Info!=null)
                    {
                        if (Info.AppId!=null) Catalog.Matches.TryGetValue(Info.AppId,out App);
                        if (App==null && Info.Target!=null) Catalog.Matches.TryGetValue(Info.Target,out App);
                    }
                    if (!Owner.DragTargets.TryGetValue(Id,out var Item) || Item!=this) return 0;
                    Owner.DroppedApplications.Enqueue((Id,App?.Key ?? ""));
                    if (App!=null) Effect=4;
                    Owner.DragWake?.Invoke();
                }
                catch (Exception) { Effect=0; }
                return 0;
            }
        }

        private readonly Dictionary<int,DragTarget> DragTargets = new();
        private Action? DragWake;
        private (int Id,double X,double Y,int Phase)? Motion;
        private readonly Queue<(int Id,string Key)> DroppedApplications = new();

        public void RegisterDrag(nint Runtime, bool Granted, Action Wake)
        {
            const string Service = "DesktopDrag";
            Register(Runtime,Service,"Watch","(Self: DesktopDrag, Owner: string, Enabled: boolean) -> number",WatchDrag);
            Register(Runtime,Service,"Region",
                "(Self: DesktopDrag, Owner: string, X: number, Y: number, Width: number, Height: number, Caption: string) -> number",DropRegion);
            if (Lui_RegisterHostSignal(Runtime,Service,"Motion","Signal<number, number, number, number>")!=1 ||
                Lui_RegisterHostSignal(Runtime,Service,"Application","Signal<number, string>")!=1)
                throw new InvalidOperationException("[LUI:DesktopDrag] Signal registration failed");
            if (Granted) DragWake=Wake;
        }

        private int WatchDrag(nint Context, nint Args, uint Count, out Value Output)
        {
            Output=Result();
            if (Count!=2 || Argument(Args,1).Type!=1) return 0;
            var (Id,View)=Find(Args);
            if (DragWake==null || View==null) return 1;
            try
            {
                if (Argument(Args,1).Boolean==0) RemoveDrag(Id);
                else if (!DragTargets.ContainsKey(Id))
                {
                    DragTarget Target=new(this,Id,View.Handle);
                    if (RegisterDragDrop(Target.Handle,Target)<0) return 1;
                    DragTargets.Add(Id,Target);
                }
                Output=Result(1);
            }
            catch (Exception) { RemoveDrag(Id); }
            return 1;
        }

        private int DropRegion(nint Context, nint Args, uint Count, out Value Output)
        {
            Output=Result();
            if (Count!=6 || !Integer(Args,1,out int X) || !Integer(Args,2,out int Y) ||
                !Integer(Args,3,out int W) || !Integer(Args,4,out int H)) return 0;
            var Caption=Argument(Args,5);
            if (!ApplicationAccess || Caption.Type!=3 || Caption.TextLength>256 || X<0 || Y<0 || W<0 || H<0 ||
                !DragTargets.TryGetValue(Find(Args).Id,out var Area)) return 1;
            Area.Region=new Rect { Left=X,Top=Y,Right=X+W,Bottom=Y+H };
            Output=Result(1);
            return 1;
        }

        private void RemoveDrag(int Id)
        {
            if (!DragTargets.Remove(Id,out var Target)) return;
            if (Motion?.Id==Id) Motion=null;
            RevokeDragDrop(Target.Handle);
        }
        public void StopDrag()
        {
            DragWake=null;
            foreach (int Id in DragTargets.Keys.ToArray()) RemoveDrag(Id);
            DroppedApplications.Clear();
            Motion=null;
        }

        public unsafe void PumpDrag(nint Runtime)
        {
            if (DragWake==null) return;
            if (Motion is { } Data)
            {
                Motion=null;
                Value* Input=stackalloc Value[4] { Result(Data.Id),Result(Data.X),Result(Data.Y),Result(Data.Phase) };
                if (Lui_EmitHostSignal(Runtime,"DesktopDrag","Motion",ref Input[0],4)!=1) Motion??=Data;
            }
            if (DroppedApplications.TryDequeue(out var Request) && Windows.ContainsKey(Request.Id))
            {
                Value* Payload=stackalloc Value[2] { Result(Request.Id), ReplyBytes(Encoding.ASCII.GetBytes(Request.Key)) };
                Lui_EmitHostSignal(Runtime,"DesktopDrag","Application",ref Payload[0],2);
            }
        }
    }
}
