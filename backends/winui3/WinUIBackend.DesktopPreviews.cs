using System.Runtime.InteropServices;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // A thumbnail is a live compositor relationship. No bitmap, native
        // handle, or capture stream crosses into the application.
        [StructLayout(LayoutKind.Sequential, Pack = 1)] // dwmapi.h uses pshpack1.h
        private struct ThumbnailProperties
        {
            public uint Flags;
            public Rect Destination, Source;
            public byte Opacity;
            public int Visible, ClientOnly;
        }
        [DllImport("dwmapi", ExactSpelling = true)]
        private static extern int DwmRegisterThumbnail(nint Destination, nint Source, out nint Thumbnail);
        [DllImport("dwmapi", ExactSpelling = true)]
        private static extern int DwmQueryThumbnailSourceSize(nint Thumbnail, out Point Size);
        [DllImport("dwmapi", ExactSpelling = true)]
        private static extern int DwmUpdateThumbnailProperties(nint Thumbnail, ref ThumbnailProperties Properties);
        [DllImport("dwmapi", ExactSpelling = true)]
        private static extern int DwmUnregisterThumbnail(nint Thumbnail);

        private sealed class Thumbnail(string Id, nint Owner, nint Source, nint Handle)
        {
            public readonly string Identity = Id;
            public readonly byte[] Token = System.Text.Encoding.UTF8.GetBytes(Id);
            public readonly nint SourceWindow = Source;
            public readonly nint Parent = Owner;
            public int X, Y, Width, Height;
            private int LastX, LastY, LastWidth, LastHeight;

            public static Thumbnail? Create(string Id, nint Owner, nint Source) =>
                DwmRegisterThumbnail(Owner, Source, out nint Handle) >= 0 ? new Thumbnail(Id, Owner, Source, Handle) : null;

            public void Release() => DwmUnregisterThumbnail(Handle);

            public bool Position()
            {
                if (IsIconic(Parent) || !GetClientRect(Parent, out var Client) ||
                    DwmQueryThumbnailSourceSize(Handle, out var Size) < 0 || Size.X < 1 || Size.Y < 1) return false;
                double Scale = Math.Max(1U, GetDpiForWindow(Parent)) / 96.0;
                int L = (int)Math.Round(X * Scale), T = (int)Math.Round(Y * Scale);
                int W = Math.Min((int)Math.Round(Width * Scale), Client.Right - L);
                int H = Math.Min((int)Math.Round(Height * Scale), Client.Bottom - T);
                if (W <= 0 || H <= 0) return false;
                double Ratio = Math.Min((double)W / Size.X, (double)H / Size.Y);
                int Span = Math.Max(1, (int)Math.Round(Size.X * Ratio)), Depth = Math.Max(1, (int)Math.Round(Size.Y * Ratio));
                L += (W - Span) / 2;
                T += (H - Depth) / 2;
                if (L == LastX && T == LastY && Span == LastWidth && Depth == LastHeight) return true;
                var Properties = new ThumbnailProperties {
                    Flags = 1 | 4 | 8, Opacity = 255, Visible = 1,
                    Destination = new Rect { Left = L, Top = T, Right = L + Span, Bottom = T + Depth }
                };
                if (DwmUpdateThumbnailProperties(Handle, ref Properties) < 0) return false;
                (LastX, LastY, LastWidth, LastHeight) = (L, T, Span, Depth);
                return true;
            }
        }

        private readonly Dictionary<(int Owner, int Slot), Thumbnail> Thumbnails = new();
        private nint PreviewInventory;

        public void RegisterPreviews(nint Runtime, nint Inventory, bool Granted)
        {
            Register(Runtime, "DesktopPreviews", "Present",
                "(Self: DesktopPreviews, Owner: string, Slot: number, Id: string, X: number, Y: number, Width: number, Height: number) -> number",
                PresentPreview);
            Register(Runtime, "DesktopPreviews", "Clear", "(Self: DesktopPreviews, Owner: string) -> number", ClearPreviews);
            PreviewInventory = Granted ? Inventory : 0;
        }

        private void ReleasePreview((int Owner, int Slot) Key)
        {
            if (Thumbnails.Remove(Key, out var Preview)) Preview.Release();
        }

        private int RemovePreviews(int Owner)
        {
            if (Thumbnails.Count == 0) return 0;
            int Removed = 0;
            foreach (var Key in Thumbnails.Keys.ToArray())
                if (Owner == 0 || Key.Owner == Owner) { ReleasePreview(Key); ++Removed; }
            return Removed;
        }

        public void StopPreviews()
        {
            RemovePreviews(0);
            PreviewInventory = 0;
        }

        public unsafe void PrunePreviews()
        {
            if (Thumbnails.Count == 0) return;
            // Dictionary.Remove during enumeration is supported on .NET Core 3+.
            foreach (var (Key, Preview) in Thumbnails)
            {
                if (!Windows.TryGetValue(Key.Owner, out var Owner) ||
                    Owner.Target is not { IsAlive: true, Visible: true, NativeClosed: false })
                {
                    ReleasePreview(Key);
                    continue;
                }
                fixed (byte* Text = Preview.Token)
                {
                    if (Lui_ResolveWindowsInventory(PreviewInventory, (nint)Text, (uint)Preview.Token.Length) != Preview.SourceWindow ||
                        !Preview.Position()) ReleasePreview(Key);
                }
            }
        }

        private int ClearPreviews(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 1) return 0;
            int Owner = Find(Args).Id;
            if (Owner != 0) Output = Result(RemovePreviews(Owner));
            return 1;
        }

        private int PresentPreview(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 7 || !Integer(Args, 1, out int Slot) || !Integer(Args, 3, out int X) ||
                !Integer(Args, 4, out int Y) || !Integer(Args, 5, out int W) || !Integer(Args, 6, out int H)) return 0;
            var Name = Argument(Args, 2);
            if (PreviewInventory == 0 || Slot is < 1 or > 12 || W < 1 || H < 1 || X < 0 || Y < 0 ||
                Name.Type != 3 || Name.Text == 0 || Name.TextLength is 0 or > 24) return 1;
            var (Owner, Target) = Find(Args);
            if (Target is not { } Window) return 1;
            var Key = (Owner, Slot);
            try
            {
                nint TargetHandle = Window.Handle;
                nint Source = Lui_ResolveWindowsInventory(PreviewInventory, Name.Text, (uint)Name.TextLength);
                if (Source == 0 || Source == TargetHandle) { ReleasePreview(Key); return 1; }
                string Id = Marshal.PtrToStringUTF8(Name.Text, (int)Name.TextLength)!;
                if (!Thumbnails.TryGetValue(Key, out var Item) || Item.Identity != Id ||
                    Item.SourceWindow != Source || Item.Parent != TargetHandle)
                {
                    ReleasePreview(Key);
                    if (Thumbnails.Count >= 24) return 1;
                    Item = Thumbnail.Create(Id, TargetHandle, Source);
                    if (Item == null) return 1;
                    Thumbnails[Key] = Item;
                }
                (Item.X, Item.Y, Item.Width, Item.Height) = (X, Y, W, H);
                if (Item.Position()) Output = Result(1);
                else ReleasePreview(Key);
            }
            catch (Exception) { ReleasePreview(Key); }
            return 1;
        }
    }
}
