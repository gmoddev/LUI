# Direct2D for Windows

This experimental renderer targets compact, mostly idle Windows applications. The first consumer is the independently versioned LUI Taskbar. LUI owns rendering, input, native window lifetime and the trusted desktop interfaces. Layout decisions, icons, grouping, pin policy, search results, interaction and shell handoff remain in the consumer. WinUI stays available.

## Choose a host

| Binary | Responsibilities | Runtime |
| --- | --- | --- |
| `LuiDirect2D.dll` | Renders an existing LUI runtime on its STA owner thread | Native C++, Direct2D, DirectWrite, Win32, WIC and UI Automation |
| `Lui.Direct2D.Native.exe` | Loads a prepared project, declares storage and host grants, optionally installs the external window inventory, window icons and layout | Native C++ without a CLR |
| `Lui.Direct2D.exe` | Supplies the Windows desktop adapters used by the full taskbar | Self-contained .NET 10 x64, with no WinUI or Windows App SDK runtime |
| `Lui.WinUI.exe` | XAML host with the existing controls and Windows desktop adapters | .NET 10 x64 and Windows App SDK |

The standalone executable supports `HostServices`, `Storage` and the `DesktopWindows`, `DesktopWindowIcons` and `DesktopWindowLayout` declarations. It rejects unsupported declarations. The full taskbar uses additional services for installed applications, launcher identities, pins, panels, drag targets, previews and shell recovery. Its managed adapter loads the private renderer DLL. The runtime and renderer have no dependency on the adapter.

## Build on the Windows worker

Start with the repository's configured Windows x64 CMake build tree, locked dependencies and .NET 10 SDK. The renderer requires the desktop headers and libraries from a Windows 10 or newer SDK. The commands below belong on the separate Windows build machine. Set `$Build` to the configured build tree, `$Guard` to the matching ShellGuard binary and `$Output` to a fresh staging directory. Use the same configuration for all components.

```powershell
& .\scripts\Build-Direct2D.ps1 -Build $Build -Output $Output -ShellGuard $Guard
```

[The build script](../scripts/Build-Direct2D.ps1) checks the source tree, runs the isolated native tests, and verifies that both hosts use the same runtime and renderer. Use `-NativeOnly` to skip the .NET step or `-NoRestore` with a previously restored project. For a native-only project, stage `Lui.Direct2D.Native.exe`, `LuiDirect2D.dll` and `LuiRuntime.dll` from the same build. For a managed project retain the entire self-contained output. Use the redistributable runtime and license files required by the chosen native toolchain and dependencies. Keep service binaries and the renderer together. Neither host selects a different renderer on failure.

Both entry points take `--project <path-to-lui.json>` and an optional explicit `--allow-native` for a trusted project. Omitting the latter denies the protected desktop grants. The guard is an independent executable. Launching the renderer makes no changes to Explorer or the user's login shell.

## Rendering and ownership

* [Direct2D.h](../backends/direct2d/Direct2D.h) defines a private versioned host boundary. Create one renderer per runtime before starting a project. The STA host supplies window lifecycle, owner-pump and desktop-wheel callbacks. Stop desktop services, destroy the runtime, retire the inventory, release the renderer, then uninitialize OLE. Do not unload the DLL while any provider, window or callback is alive.
* [Renderer.cpp](../backends/direct2d/Renderer.cpp) consumes the existing presentation and input ABI. The canonical window presentation supplies clip, order, visibility and eligibility. Geometry is refreshed on changes. Paint-only updates invalidate the affected region. The owner processes bounded batches and can park for up to 250 ms when work and recent input are absent. Input and inventory notifications wake the owner. An outstanding task keeps the usual 16 ms fallback.
* [Canvas.cpp](../backends/direct2d/Canvas.cpp) binds a shared software DC target to the dirty rectangle. One brush and retained DirectWrite layouts serve all windows on that owner. This avoids a GPU swap chain and continuous presentation for each small panel. A lost target discards device resources. The next paint recreates them from retained inputs.
* The renderer shares active images by runtime identity or captured asset name. A weak reference never keeps a bitmap alive on its own. Named blobs are captured before execution with limits of 1 MiB each, 1,024 names and 64 MiB total. Active pixel storage is budgeted at 32 MiB across 2,048 images, up to 16 MiB per image. Limits account for decoded pixels, excluding runtime input buffers, temporary decoding storage, driver overhead and the host. WIC accepts PNG or JPEG. Raw input uses premultiplied BGRA8. Encoded data is decoded on the owner during image completion. Large photo workloads need separate latency qualification.
* [Input.cpp](../backends/direct2d/Input.cpp) uses the runtime hit test, captures the pressed target, reports cancellations and tracks hover through parent containers. Keyboard navigation, focus and shortcuts use the existing LUI events. Only a focused text field creates a native EDIT child for selection, IME and the caret. [Accessibility.cpp](../backends/direct2d/Accessibility.cpp) creates a UI Automation provider on demand. Virtual controls use weak owners and a per-node version to reject stale actions.
* [WindowsDesktopHost.cs](../backends/windows/WindowsDesktopHost.cs) shares desktop registration, service pumping and teardown with WinUI. The service implementations remain at their existing source paths. Each project selects its own view, display watcher and file-drop integration. WinUI also reuses a rectangle geometry for the lifetime of an element clip.

## Shared Windows edge behavior

Both desktop hosts use the same panel registration and edge services. A retracted AppBar keeps a clipped edge band inside its display. Pointer entry and `WM_SETCURSOR` schedule one owner-thread pass. The fallback pump still samples a stationary pointer when another window receives the native event. Reconfiguration clears the old hover state after successful retraction. A transition between displays delivers the new entry first, then pumps any departure after listeners return. No global input hook or activation is needed.

A window can extend beyond its visible DWM frame. The adapter checks the actual pointer against the negotiated band and panel frame before accepting an invisible resize border from a maximized or resizable window. It excludes visible content, topmost windows and the AppBar fullscreen state from that exception. A band raise uses `SWP_NOACTIVATE` and returns to the normal window band. The application owns the decision to expose a panel, keep it up while a menu is open and delay retraction.

The dock tests include a non-input desktop comparison with synthetic obstruction readings, real HWND placement and the real application's edge listeners. A hidden strip can also be observed passively in a separate user session test. Neither test should generate system mouse input.

## Independent recovery clock

The shell handshake stores unsigned 32-bit Win32 uptime samples in the existing version-one shared mapping. Both Windows hosts and the native watcher sample `GetTickCount`. On either side the reader takes a snapshot of the other process's timestamp before reading the clock. Reversing the order can subtract a heartbeat from an earlier time and produce a very large unsigned age. The host confirms the guard identity and timestamp still match before declaring it absent.

The guard still requires a live, visible panel cohort, the expected owner and a Luau acknowledgment within five seconds. The host restores Windows if the guard stops checking in for over 3.5 seconds. The rollover, interleaved update, changed identity and timeout boundary tests use an anonymous mapping. They never touch a real desktop lease. An error status of 8 can also mean that the owner disappeared, became hidden or no longer matches its registration. The status alone does not distinguish the cause.

## Qualification boundary

The implemented visual controls are windows, frames, scrolling frames, labels, buttons, images, text boxes, check boxes, sliders and progress bars. Layout helpers pass through to the core. The backend does not implement CodeEditor, FrameSurface, full platform dialogs or the entire XAML template and accessibility model. It does not provide a general touch or pen implementation. Native file drag accepts a file link in a registered region. The edge test exercises simulated AppBar fullscreen notifications on all three displays. Exclusive fullscreen games, physical mixed-DPI transitions and broader editing and assistive-technology support remain unqualified.

[The native fixture](../tests/direct2d/Renderer.cpp) creates an isolated desktop and checks three lifecycle rounds, registration validation, successful and failed images, resource lifetime, keyboard activation, parent hover, cancellation and reparenting. Its optional `--inspect` mode only queries an identified renderer on a dedicated non-input test desktop. The taskbar repository supplies paired performance runs, interaction captures and desktop integration tests. Do not infer physical display hot-plug, screen reader, IME, foreground prevention, full-screen overlay or crash recovery qualification from those tests.

## Engineering references

The following sources describe the underlying APIs. The consumer's benchmark supplies the measurements.

* [Direct2D での描画](https://learn.microsoft.com/ja-jp/windows/win32/learnwin32/drawing-with-direct2d) covers the draw cycle and recreating target resources.
* [提高 Direct2D 应用的性能](https://learn.microsoft.com/zh-cn/windows/win32/direct2d/improving-direct2d-performance) and [Improving the performance of Direct2D apps](https://learn.microsoft.com/en-us/windows/win32/direct2d/improving-direct2d-performance) cover resource reuse and batching.
* [D1186 DC Render Target Requires BindDC](https://learn.microsoft.com/en-us/windows/win32/direct2d/d1186) describes binding the destination before drawing.
* [实现Server-Side UI 自动化提供程序](https://learn.microsoft.com/zh-cn/windows/win32/winauto/uiauto-serversideprovider) and [ProviderOptions](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationcore/ne-uiautomationcore-provideroptions) describe provider fragments and COM threading.
* [.NET アプリケーションの発行の概要](https://learn.microsoft.com/ja-jp/dotnet/core/deploying/) describes what a self-contained .NET application includes.
* [WM_SETCURSOR メッセージ (Winuser.h)](https://learn.microsoft.com/ja-jp/windows/win32/menurc/wm-setcursor) describes dispatch to the parent before default handling.
* [GetWindowRect 函数 （winuser.h）](https://learn.microsoft.com/zh-cn/windows/win32/api/winuser/nf-winuser-getwindowrect) and [WindowFromPoint 函数 (winuser.h)](https://learn.microsoft.com/zh-cn/windows/win32/api/winuser/nf-winuser-windowfrompoint) distinguish geometry, invisible sizing borders and hit testing. [ABN_FULLSCREENAPP message](https://learn.microsoft.com/en-us/windows/win32/shell/abn-fullscreenapp) documents the shell's z-order guidance.
* [Fancy toolbar with auto-hide 'Always' cannot be revealed while a maximized window is in the foreground](https://github.com/eythaann/Seelen-UI/issues/1993) reports a similar symptom in another application. It provides anecdotal context only. The LUI tests reproduce specific LUI state transitions and geometry cases.
* [GetTickCount 函数 （sysinfoapi.h）](https://learn.microsoft.com/zh-cn/windows/win32/api/sysinfoapi/nf-sysinfoapi-gettickcount) covers resolution and 32-bit wraparound. [破壊的変更: Environment.TickCount が Windows のタイムアウト動作と一致しました](https://learn.microsoft.com/ja-jp/dotnet/core/compatibility/core-libraries/11/environment-tickcount-windows-behavior) documents a later runtime change affecting sleep accounting. The tested host uses .NET 10. A fixed Win32 time source keeps future runtime changes out of the protocol.
