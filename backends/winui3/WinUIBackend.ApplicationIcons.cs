using System.Runtime.InteropServices;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        private const int MaxIconPixels = 96;

        public void RegisterApplicationIcons(nint Runtime)
        {
            Register(Runtime, "DesktopApplicationIcons", "Read",
                "(Self: DesktopApplicationIcons, Key: string, Pixels: number) -> string", ReadApplicationIcon);
        }

        private int ReadApplicationIcon(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = ReplyBytes([]);
            if (!ApplicationAccess || Count != 2 || !Integer(Args, 1, out int Edge) ||
                Edge is < 12 or > MaxIconPixels || Argument(Args, 1).Number != Edge ||
                ResolveLauncher(Args, 1) is not { } App) return 1;
            Output = ReplyBytes(Launchers!.Icon(App, Edge));
            return 1;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct ShellBitmap
        {
            public int Kind, Width, Height, Stride;
            public ushort Planes, Bits;
            public nint Buffer;
        }

        [DllImport("gdi32", EntryPoint = "GetObjectW", ExactSpelling = true)]
        private static extern int BitmapDescription(nint Handle, int Size, out ShellBitmap Data);

        // GetDIBits can return straight alpha, notably for packaged app artwork.
        // A channel brighter than a nonzero alpha cannot be premultiplied. Treat
        // this as a property of the entire bitmap, not just its brighter edges.
        // Preserve already associated pixels and clear any hidden RGB.
        private static byte[] IconPixels(byte[] Input, int Size, int Edge)
        {
            bool Straight = false;
            for (int I = 0; I < Input.Length; I += 4)
            {
                int A = Input[I + 3];
                if (A == 0) Input[I] = Input[I + 1] = Input[I + 2] = 0;
                else if (Input[I] > A || Input[I + 1] > A || Input[I + 2] > A) Straight = true;
            }
            if (Straight)
            {
                for (int I = 0; I < Input.Length; I += 4)
                {
                    int A = Input[I + 3];
                    if (A is 0 or 255) continue;
                    for (int C = I; C < I + 3; C++) Input[C] = (byte)((Input[C] * A + 127) / 255);
                }
            }
            if (Size == Edge) return Input;

            // Area filter in premultiplied space. Use integer overlap weights so
            // the actual HBITMAP dimensions can differ from the requested ones.
            byte[] Output = new byte[Edge * Edge * 4];
            int Area = Size * Size;
            for (int Y = 0; Y < Edge; Y++)
            for (int X = 0; X < Edge; X++)
            {
                int Left = X * Size, Top = Y * Size, Right = Left + Size, Bottom = Top + Size;
                int B = 0, G = 0, R = 0, A = 0;
                for (int V = Top / Edge; V * Edge < Bottom; V++)
                {
                    int Height = Math.Min(Bottom, (V + 1) * Edge) - Math.Max(Top, V * Edge);
                    for (int U = Left / Edge; U * Edge < Right; U++)
                    {
                        int Weight = Height * (Math.Min(Right, (U + 1) * Edge) - Math.Max(Left, U * Edge));
                        int I = (V * Size + U) * 4;
                        B += Input[I] * Weight;
                        G += Input[I + 1] * Weight;
                        R += Input[I + 2] * Weight;
                        A += Input[I + 3] * Weight;
                    }
                }
                int Start = (Y * Edge + X) * 4;
                Output[Start] = (byte)((B + Area / 2) / Area);
                Output[Start + 1] = (byte)((G + Area / 2) / Area);
                Output[Start + 2] = (byte)((R + Area / 2) / Area);
                Output[Start + 3] = (byte)((A + Area / 2) / Area);
            }
            return Output;
        }
    }
}
