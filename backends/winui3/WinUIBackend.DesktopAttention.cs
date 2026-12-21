using System.Runtime.InteropServices;
using System.Text;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // RegisterShellHookWindow is optional and version-sensitive. Listen
        // only on the requesting runtime's surface. No global code injection.
        [DllImport("user32", ExactSpelling = true)]
        private static extern bool RegisterShellHookWindow(nint Window);
        [DllImport("user32", ExactSpelling = true)]
        private static extern bool DeregisterShellHookWindow(nint Window);
        [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
        private static extern uint Lui_WindowsInventoryToken(nint Provider, nint Window, [Out] byte[] Text, uint Size);

        private nint AttentionInventory, AttentionWindow;
        private int AttentionOwner;
        private uint AttentionMessage;
        private PanelProcedure? AttentionCallback;
        private readonly Queue<string> AttentionQueue = new();
        private readonly byte[] AttentionText = new byte[24];

        public void RegisterAttention(nint Runtime, nint Inventory, bool Granted)
        {
            Register(Runtime, "DesktopAttention", "Watch",
                "(Self: DesktopAttention, Owner: string, Enabled: boolean) -> number", WatchAttention);
            if (Lui_RegisterHostSignal(Runtime, "DesktopAttention", "Requested", "Signal<string>") != 1)
                throw new InvalidOperationException("[LUI:DesktopAttention] Signal registration failed");
            if (!Granted || Inventory == 0) return;
            AttentionInventory = Inventory;
            AttentionMessage = RegisterWindowMessage("SHELLHOOK");
            AttentionCallback = ObserveAttention;
        }

        private nint ObserveAttention(nint Window, uint Message, nuint WParam, nint LParam, nuint Id, nuint Data)
        {
            try
            {
                if (Window == AttentionWindow && Message == WmDestroy) StopAttention();
                if (Window == AttentionWindow && Message == AttentionMessage && WParam == 0x8006 && LParam != 0 &&
                    AttentionQueue.Count < 32) // HSHELL_FLASH
                {
                    // Snapshot the current opaque lifetime token synchronously.
                    // Dispatch later, after the inventory consumed retirements.
                    uint Size = Lui_WindowsInventoryToken(AttentionInventory, LParam, AttentionText, (uint)AttentionText.Length);
                    if (Size > 0)
                    {
                        string Token = Encoding.ASCII.GetString(AttentionText, 0, (int)Size);
                        if (!AttentionQueue.Contains(Token)) AttentionQueue.Enqueue(Token);
                    }
                }
            }
            catch (Exception) { /* Best effort. Always let the host process this message. */ }
            return DefSubclassProc(Window, Message, WParam, LParam);
        }

        private int WatchAttention(nint Context, nint Args, uint Count, out Value Output)
        {
            Output = Result();
            if (Count != 2 || Argument(Args, 1).Type != 1) return 0;
            var (Id, View) = Find(Args);
            if (View == null || AttentionCallback == null || AttentionMessage == 0) return 1;
            try
            {
                if (Argument(Args, 1).Boolean == 0) RemoveAttention(Id);
                else if (Id != AttentionOwner)
                {
                    StopAttention();
                    nint Window = View.Handle;
                    if (!SetWindowSubclass(Window, AttentionCallback, (nuint)Id, 0)) return 1;
                    if (!RegisterShellHookWindow(Window))
                    {
                        RemoveWindowSubclass(Window, AttentionCallback, (nuint)Id);
                        return 1;
                    }
                    AttentionWindow = Window;
                    AttentionOwner = Id;
                }
                Output = Result(1);
            }
            catch (Exception) { StopAttention(); }
            return 1;
        }

        public void PumpAttention(nint Runtime)
        {
            if (AttentionQueue.Count == 0) return;
            int Budget = 8;
            while (Budget-- > 0 && AttentionQueue.TryDequeue(out var Token))
            {
                Value Input = ReplyBytes(Encoding.ASCII.GetBytes(Token));
                if (Lui_EmitHostSignal(Runtime, "DesktopAttention", "Requested", ref Input, 1) != 1)
                {
                    AttentionQueue.Enqueue(Token);
                    break;
                }
            }
        }

        private void RemoveAttention(int Id)
        {
            if (AttentionOwner == Id) StopAttention();
        }

        public void StopAttention()
        {
            if (AttentionWindow == 0) return;
            DeregisterShellHookWindow(AttentionWindow);
            RemoveWindowSubclass(AttentionWindow, AttentionCallback!, (nuint)AttentionOwner);
            AttentionWindow = 0;
            AttentionOwner = 0;
            AttentionQueue.Clear();
        }
    }
}
