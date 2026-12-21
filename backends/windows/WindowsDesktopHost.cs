using System.Runtime.InteropServices;
using Lui.Project;

namespace Lui.Desktop;

// Desktop integrations operate only on this runtime's registered top-level windows.
// No XAML objects or rendering policy pass through the service contract.
internal abstract partial class WindowsDesktopHost
{
    protected nint Runtime;
    protected nint DesktopInventory;
    private InventoryWake? DesktopInventoryWake;
    protected abstract void PostDesktopInventory();

    protected abstract class DesktopView
    {
        public bool IsAlive = true, Visible = true, NativeClosed, ActivateOnShow = true;
        public abstract nint Handle { get; }
        public virtual bool CanConfigure => Handle != 0;
        public virtual double? RasterScale => null;
        public virtual object? DropRoot => null;
        public abstract (int X, int Y, int Width, int Height) Frame { get; }
        public abstract void MoveAndResize(int X, int Y, int Width, int Height);
        public abstract void ActivateWindow();
    }

    protected void RegisterDesktopProject(PreparedProject Project, bool AllowNative, Action ResumeTimer)
    {
        if (Project.Manifest.TryGetProperty("ExtensionDeclarations", out var Declarations)) {
            bool WindowIcons = false, WindowLayout = false, Launchers = false, Previews = false, Attention = false;
            foreach (var Declaration in Declarations.EnumerateArray()) {
                switch (Path.GetFileName(Declaration.GetString())) {
                case "DesktopWindowMetrics.json": StartWindowMetrics(); break;
                case "DesktopPlacement.json": StartDesktopPlacement(); break;
                case "DesktopSurface.json": (WindowMetrics ??= new DesktopMetrics()).RegisterSurfaces(Runtime); break;
                case "DesktopPanel.json": (WindowMetrics ??= new DesktopMetrics()).RegisterPanels(Runtime, AllowNative); break;
                case "DesktopPreferences.json": (WindowMetrics ??= new DesktopMetrics()).RegisterPreferences(Runtime, AllowNative); break;
                case "DesktopLaunchers.json": Launchers = true; break;
                case "DesktopIcons.json":
                    WindowIcons = true;
                    (WindowMetrics ??= new DesktopMetrics()).RegisterApplicationIcons(Runtime);
                    break;
                case "DesktopApplications.json": (WindowMetrics ??= new DesktopMetrics()).RegisterApplications(Runtime, AllowNative); break;
                case "DesktopSystem.json": (WindowMetrics ??= new DesktopMetrics()).RegisterSystem(Runtime, AllowNative); break;
                case "DesktopDestinations.json": (WindowMetrics ??= new DesktopMetrics()).RegisterDestinations(Runtime, AllowNative); break;
                case "DesktopAttention.json": Attention = true; break;
                case "DesktopEdge.json": (WindowMetrics ??= new DesktopMetrics()).RegisterEdge(Runtime, AllowNative, PostDesktopInventory); break;
                case "DesktopShell.json":
                    (WindowMetrics ??= new DesktopMetrics()).RegisterEdge(Runtime, AllowNative, PostDesktopInventory);
                    WindowMetrics.RegisterShell(Runtime, AllowNative);
                    break;
                case "DesktopDrag.json": (WindowMetrics ??= new DesktopMetrics()).RegisterDrag(Runtime, AllowNative, ResumeTimer); break;
                case "DesktopPreviews.json": Previews = true; break;
                case "DesktopWindows.json": StartDesktopInventory(AllowNative); break;
                case "DesktopWindowIcons.json": WindowIcons = true; break;
                case "DesktopWindowLayout.json": WindowLayout = true; break;
                }
            }
            if (Launchers) (WindowMetrics ??= new DesktopMetrics()).RegisterLaunchers(Runtime, DesktopInventory, AllowNative);
            if (Attention) (WindowMetrics ??= new DesktopMetrics()).RegisterAttention(Runtime, DesktopInventory, AllowNative);
            if (Previews) (WindowMetrics ??= new DesktopMetrics()).RegisterPreviews(Runtime, DesktopInventory, AllowNative);
            if (WindowLayout && (DesktopInventory == 0 || Lui_RegisterWindowsInventoryLayout(DesktopInventory) != 1))
                throw new InvalidOperationException("[LUI:DesktopWindowLayout] Desktop inventory required");
            if (WindowIcons && (DesktopInventory == 0 || Lui_RegisterWindowsInventoryIcons(DesktopInventory) != 1))
                throw new InvalidOperationException("[LUI:DesktopWindowIcons] Desktop inventory required");
        }
    }

    protected void PumpDesktopServices()
    {
        WindowMetrics?.PumpPreferences(Runtime);
        WindowMetrics?.PumpSystem(Runtime);
        WindowMetrics?.PumpLaunchers(Runtime);
        WindowMetrics?.PumpPanels();
        WindowMetrics?.PumpShell(Runtime);
        WindowMetrics?.PumpEdges(Runtime);
        WindowMetrics?.PumpSurfaces(Runtime, DesktopInventory);
        if (DesktopInventory != 0) Lui_PumpWindowsInventory(DesktopInventory);
        WindowMetrics?.PrunePreviews();
        WindowMetrics?.PumpDrag(Runtime);
        WindowMetrics?.PumpDestinations(Runtime);
        WindowMetrics?.PumpAttention(Runtime);
    }

    protected void StopDesktopServices()
    {
        WindowMetrics?.StopShell();
        WindowMetrics?.StopAttention();
        WindowMetrics?.StopDestinations();
        WindowMetrics?.StopDrag();
        WindowMetrics?.StopPreviews();
        WindowMetrics?.StopSystem();
        WindowMetrics?.StopPreferences();
        WindowMetrics?.StopLaunchers();
        WindowMetrics?.StopPanels();
        WindowMetrics?.StopSurfaces();
        WindowMetrics?.ReleaseOwners();
    }

    // The inventory is retained until the runtime has finished destroying views.
    protected void StopDesktopInventory()
    {
        Lui_StopWindowsInventory(DesktopInventory);
        DesktopInventory = 0;
        DesktopInventoryWake = null;
    }

    private void StartDesktopInventory(bool Granted)
    {
        if (DesktopInventory != 0) return;
        DesktopInventoryWake = PostDesktopInventory;
        DesktopInventory = Lui_StartWindowsInventory(Runtime, Granted ? 1 : 0, DesktopInventoryWake);
        if (DesktopInventory == 0)
            throw new InvalidOperationException("[LUI:DesktopWindows] RegistrationFailed");
        if (Granted) PostDesktopInventory();
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate void InventoryWake();
    [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
    private static extern nint Lui_StartWindowsInventory(nint Runtime, int Granted, InventoryWake Wake);
    [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
    private static extern int Lui_RegisterWindowsInventoryIcons(nint Provider);
    [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
    private static extern int Lui_RegisterWindowsInventoryLayout(nint Provider);
    [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
    private static extern void Lui_WindowsInventoryDisplaysChanged(nint Provider);
    [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
    private static extern void Lui_PumpWindowsInventory(nint Provider);
    [DllImport("LuiRuntime", CallingConvention = CallingConvention.Cdecl)]
    private static extern void Lui_StopWindowsInventory(nint Provider);
}
