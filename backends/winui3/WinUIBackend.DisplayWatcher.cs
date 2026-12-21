using Microsoft.UI.Windowing;
using System.Runtime.InteropServices;
using Lui.WinUI;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        private DisplayAreaWatcher? Watcher;
        partial void StartWatcher()
        {
            Watcher = DisplayArea.CreateWatcher();
            Watcher.Added += (_, _) => Interlocked.Exchange(ref DisplayPending, 1);
            Watcher.Updated += (_, _) => Interlocked.Exchange(ref DisplayPending, 1);
            Watcher.Removed += (_, _) => Interlocked.Exchange(ref DisplayPending, 1);
            Watcher.Start();
        }

        partial void StopWatcher()
        {
            if (Watcher == null) return;
            try { Watcher.Stop(); }
            catch (Exception Error) when (Error is COMException or InvalidOperationException)
            {
                LuiDiagnostics.Error("DesktopSurface", "Display watcher stopped during shutdown");
            }
            Watcher = null;
        }
    }
}
