using Microsoft.UI.Dispatching;

namespace Lui.WinUI;

internal sealed partial class WinUIBackend
{
    private DispatcherQueue? DesktopInventoryQueue;
    private bool DesktopInventoryPosted;

    protected override void PostDesktopInventory()
    {
        if (IsDisposed || IsDisposing || DesktopInventoryPosted) return;
        try {
            DesktopInventoryQueue ??= DispatcherQueue.GetForCurrentThread();
            DesktopInventoryPosted = DesktopInventoryQueue?.TryEnqueue(DispatcherQueuePriority.Low, PumpDesktopInventory) == true;
        } catch { DesktopInventoryPosted = false; }
    }

    private void PumpDesktopInventory()
    {
        DesktopInventoryPosted = false;
        Pump();
    }

}
