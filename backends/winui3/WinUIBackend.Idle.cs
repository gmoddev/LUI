using Microsoft.UI.Dispatching;
using System.Runtime.InteropServices;

namespace Lui.WinUI;

internal sealed partial class WinUIBackend
{
    // Desktop panels can live for the entire session. Event callbacks still
    // dispatch immediately. Slow only the periodic fallback after the runtime,
    // its native work and user input have all been quiet for a few turns.
    private DispatcherQueueTimer? IdleTimer;
    private bool Parked;
    private long LastInput, NextThemeRead;
    private static readonly TimeSpan BusyTick = TimeSpan.FromMilliseconds(16);
    private static readonly TimeSpan IdleTick = TimeSpan.FromMilliseconds(250);

    [DllImport("LuiRuntime", CallingConvention=CallingConvention.Cdecl)]
    private static extern int Lui_HasPendingWorkV1(nint Runtime);

    internal bool StartPanelTimer()
    {
        if (DesktopInventory == 0 || WindowMetrics?.PanelEnabled != true || OwnerWake == null) return false;
        var Queue = DispatcherQueue.GetForCurrentThread();
        if (Queue == null) return false;
        IdleTimer = Queue.CreateTimer();
        IdleTimer.Interval = BusyTick;
        IdleTimer.IsRepeating = true;
        IdleTimer.Tick += PanelTick;
        LastInput = Environment.TickCount64;
        IdleTimer.Start();
        return true;
    }

    private void PanelTick(DispatcherQueueTimer Timer, object Event)
    {
        if (IdleTimer == Timer && !IsDisposed && !IsDisposing) Pump();
    }

    internal void StopPanelTimer()
    {
        if (IdleTimer == null) return;
        IdleTimer.Stop();
        IdleTimer.Tick -= PanelTick;
        IdleTimer = null;
    }

    private void ResumeTimer()
    {
        if (IdleTimer == null) return;
        LastInput = Environment.TickCount64;
        if (!Parked) return;
        Parked = false;
        IdleTimer.Interval = BusyTick;
    }

    private void UpdateIdleTimer()
    {
        if (IdleTimer == null || IsDisposing || IsDisposed) return;
        bool Quiet = !WindowResizePending && !DesktopInventoryPosted &&
            Environment.TickCount64 - LastInput >= 350 && Lui_HasPendingWorkV1(Runtime) == 0;
        if (Quiet == Parked) return;
        // CompositionTarget.Rendering otherwise requests frames at the
        // display refresh rate just to collect empty timing samples. Every
        // frame publish and changed presentation calls MarkPresentation.
        Parked = Quiet;
        if (Quiet && PresentationAt == 0) WatchRendering(false);
        IdleTimer.Interval = Quiet ? IdleTick : BusyTick;
    }
}
