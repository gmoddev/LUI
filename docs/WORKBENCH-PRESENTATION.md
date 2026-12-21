# Presenting a changing image

`LuiWorkbench/Presentation` binds a producer to a LUI `FrameSurface`. The application owns the surface, the source of its frames, and the window. Each call to `Attach(Surface, Width, Height)` returns a new ticket, even if those arguments are identical. Capture that ticket in each asynchronous producer callback. Pass it to `Submit(Ticket, Sequence, Pixels, Stride, Format)` with an increasing safe-integer sequence. The first sequence may be zero.

Attach again when the producer session, window attachment, or requested buffer dimensions change. This clears the previous image and fences outstanding submissions. A late `Detach(OldTicket)` leaves the current attachment intact. On hide, detach and pause the producer. After restore or native-device failure, create a fresh attachment and resubmit the latest content. Destroying a surface invalidates its ticket. Calling `Destroy()` on the controller clears its current target and retires the controller. The application retains ownership of each control.

Frame dimensions and stride are pixels. LUI lays out the control in logical units. Choose the requested resolution for the current surface size and display scale within the FrameSurface envelope (1920 × 1080, 8 MiB). The existing FrameSurface contract owns validation, buffer copying, bounded replacement of pending frames and backend synchronization. A successful submission means admission. Check `PlatformService:Supports("FrameSurface")` for native presentation capability and `FrameState` for backend failure. A headless runtime can accept a frame without displaying it.

The signal-analysis example submits its spectrum to a real FrameSurface on supported backends, detaches while hidden and replaces the ticket when moved. Its ordinary controls and keyboard focus remain with the dock panels. A backend without native surface support renders the example using ordinary LUI controls. Neither interface exports a raw OS or graphics handle to application scripts.

## Window metrics for dock hosts

A trusted desktop host can register the optional `DesktopWindowMetrics.json` declaration. Pass `WindowMetrics.New(MainWindow)` and the adapter's `OnWindow` callback to `DockHost.New`. Give every participating window a unique name. The provider resolves only live windows in this runtime. On Windows, logical client coordinates use the native client origin and per-window DPI. Platform outer bounds are in signed physical desktop pixels. Restoring a placement clamps it to a current monitor's working area. Secondary native windows belong to their main owner. A minimized window returns unavailable bounds to avoid overwriting its restored placement.

On Wayland, transient ownership can be supplied without a global desktop position. Use compositor placement and the dock host's window-local targeting and redock action when global coordinates are unavailable. Portable layouts store logical structure independently of optional platform placement.

On WinUI, `DesktopWindowMetrics:Read(Name, 8)` and field 9 report the extra
width and height occupied by window decorations in physical pixels. Add those
extents to a scaled client size when falling back to an ordinary framed window.

## Optional desktop window presentation

Projects with `HostServices` can stage [DesktopSurface.json](../libraries/LuiWorkbench/DesktopSurface.json)
alongside [DesktopWindowMetrics.json](../libraries/LuiWorkbench/DesktopWindowMetrics.json).
The declarations are independent of external window discovery. All operations use
unique names of live windows in the calling runtime. The WinUI host supports
the following operations. GTK advertises the same signatures and returns zero
for unavailable operations, leaving its ordinary windows to the compositor.

| Call or signal | Meaning |
| --- | --- |
| `Configure(Name, Borderless, InSwitchers, ActivateOnShow)` | Apply to a hidden window after its native creation. Borderless removes the frame and resize affordances. The two remaining flags control switcher visibility and activation on subsequent shows. Returns 1 on success. |
| `WorkArea(Name, Monitor, Field)` | Monitor 0 follows the window. Monitor 1 is primary. The rest are ordered by left then top. Fields 0 through 5 give the monitor count, signed left, signed top, width, height in physical pixels and effective scale. Treat zero dimensions or scale as unavailable. |
| `WorkArea` fields 6 through 9 | Additional physical pixels inside the work area that an auto-hide appbar can cover at the left, top, right and bottom edges. Zero if unavailable. The app chooses which insets to respect. The host uses only the per-monitor [ABM_GETAUTOHIDEBAREX query](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shappbarmessage). |
| `Activate(Name)` | Transfer keyboard focus between visible runtime windows when the caller already owns the foreground. Returns 1 only for the resulting foreground window. |
| `ActivationChanged(Id)` | Coalesced on an owner turn. The ID matches `DesktopWindowMetrics:Read(Name, 0)`. Zero means the foreground is outside the named windows. |
| `WorkAreaChanged()` | Re-read the current work area and scale after a display configuration change. Ordinals are session choices and may change after hotplug. |

An app can place an owned popup by adding its anchor's logical offsets times
the owner's scale to the signed client origin (metrics fields 6 and 7).
Use `Own` before showing the popup, `Place` to clamp its outer bounds to
the work area, and `Visible = true` after placement. The app decides when
to dismiss the popup and where keyboard focus should return. Showing an
ordinary window retains the existing activation behavior. No screen space is
reserved and no system panel is modified.

Before the first viewport notification, a pending layout can reapply the declared
window size. Keep `Window.Size` consistent with an explicit placement when changing
sizes in one turn. WinUI takes the declared outer size in physical pixels.

The implementation uses [AppWindow.Show(Boolean)](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.windowing.appwindow.show?view=windows-app-sdk-1.8)
and [DisplayAreaWatcher](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.windowing.displayareawatcher?view=windows-app-sdk-1.8).
The hidden window’s native [frame](https://learn.microsoft.com/zh-cn/windows/win32/winmsg/window-styles)
and [switcher styles](https://learn.microsoft.com/en-us/windows/win32/winmsg/extended-window-styles)
are applied with [SetWindowLongPtrW](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowlongptrw)
and [SetWindowPos](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos).
The host verifies the result and restores the previous styles on failure.
The Japanese example [WinUI3アプリのウインドウのタイトルバーを消す](https://tera1707.com/entry/2022/08/21/012207)
illustrates the separate title bar setting. In the isolated Windows test,
[OverlappedPresenter.SetBorderAndTitleBar](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.windowing.overlappedpresenter.setborderandtitlebar?view=windows-app-sdk-1.8)
left a three-pixel dialog frame at 96 DPI. Setting
[IsShownInSwitchers](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.windowing.appwindow.isshowninswitchers?view=windows-app-sdk-1.8)
to false on a desktop without Explorer also stalled startup.

## Optional edge reservations

The [DesktopPanel declaration](../libraries/LuiWorkbench/DesktopPanel.json) lets a
project with `HostServices` request space for one of its own top-level windows.
On WinUI, the host requires `--allow-native` and an Explorer desktop. GTK
returns zero for these operations. Neither declaration grants shell replacement.

| Method | Result |
| --- | --- |
| `Reserve(Name, Monitor, Edge, Thickness, AvoidAutoHide)` | 1 when the panel is registered and positioned, 0 if unavailable. Use the same monitor numbering as `DesktopSurface`. Supply `Left`, `Top`, `Right` or `Bottom`, a positive logical thickness and a boolean. |
| `Release(Name)` | 1 when the host removes a tracked panel, 0 if there was none. Also released on hide, destruction and host shutdown. |

Request the edge after native creation. An app can configure a hidden surface
first, reserve it, read the negotiated physical rectangle from
`DesktopWindowMetrics:Read` fields 1 through 4, synchronize `Window.Size` and
show it without activation. On `WorkAreaChanged`, refresh the geometry and
scale. Reserve again to change thickness or display. Use ordinary `Place` for
popups and for a floating fallback only. It clamps a window inside the work
area, which excludes the panel.

The WinUI provider uses the [application desktop toolbar protocol](https://learn.microsoft.com/en-us/windows/win32/shell/application-desktop-toolbars).
It registers the HWND with Explorer, starts [ABM_QUERYPOS](https://learn.microsoft.com/en-us/windows/win32/shell/abm-querypos)
from the monitor bounds, applies the requested thickness to the allowed edge,
then commits with [ABM_SETPOS](https://learn.microsoft.com/en-us/windows/win32/shell/abm-setpos).
For `AvoidAutoHide`, the slot includes any extra space needed for a retracted
bar to reveal itself. Only the requested thickness receives input. The host
keeps the original shell settings and uses normal window stacking. Scripts
choose the display, edge, appearance, overflow and fallback.

The host coalesces [position notifications](https://learn.microsoft.com/en-us/windows/win32/shell/abn-poschanged)
and avoids re-committing an unchanged slot. It forwards activation and position
changes, yields to [fullscreen applications](https://learn.microsoft.com/en-us/windows/win32/shell/abn-fullscreenapp)
and attempts registration again on `TaskbarCreated`. The Chinese documentation
[应用程序桌面工具栏](https://learn.microsoft.com/zh-cn/windows/win32/shell/application-desktop-toolbars)
and Japanese implementation [〖WPF〗タスクバーのようなアプリケーションを作る](https://mamesfactory.com/828/)
provide additional context on shell negotiation. Qualification depends on
the running shell and display configuration.

## Optional window icons

Declare [DesktopWindowIcons.json](../libraries/LuiWorkbench/DesktopWindowIcons.json)
alongside `DesktopWindows.json` to request a larger rendition of a live window's
icon. `DesktopWindowIcons:Read(Id, Pixels)` accepts 16, 32 or 48. It returns a
square, premultiplied BGRA byte string or the empty string when unavailable.
The original `DesktopWindows:Icon(Id)` remains a 16-pixel fallback with its
original declaration. The caller chooses the display size, caches the decoded
image and releases it on retirement. Both APIs use the same permission and
live session identity checks.

[DesktopIcons.json](../libraries/LuiWorkbench/DesktopIcons.json) is an
alternative declaration. It keeps the same window API and adds
`DesktopApplicationIcons:Read(Key, Pixels)`. Declare only one icon sidecar.
The new method requires a valid launcher key, `DesktopLaunchers`,
`DesktopApplications` and native permission. It accepts integer physical
edges from 12 through 96. Empty bytes mean pending or unavailable. GTK
returns the empty string for application artwork. On WinUI, the existing
`DesktopApplications.IconsChanged` signal tells the caller to retry pending
reads. A catalog holds up to 128 slots keyed by launcher and pixel edge.
`DesktopLaunchers:Icon(Key)` still requests 32 × 32.

The application converts its chosen logical size using the target display's
scale. The host validates the actual shell bitmap size, clears transparent
pixels and converts detected straight alpha before filtering. The detection
uses a color channel greater than nonzero alpha as evidence for the entire
bitmap. Very dark straight-alpha sources can be ambiguous. Applications
should display the resulting premultiplied BGRA bytes on a matching pixel
grid and release resources when the last view retires.

## Optional desktop preferences

[DesktopPreferences.json](../libraries/LuiWorkbench/DesktopPreferences.json)
exposes a fixed set of read-only values. WinUI requires the native grant.
`Read(Key)` returns a number, with −1 for unavailable or unknown settings.
`Changed` has no arguments. Refresh the settings after a notification and
apply only the values the user has left under system control.

| Key | Value |
| --- | --- |
| `PanelAlignment` | 0 for left, 1 for centered |
| `PanelEdge` | The primary system taskbar's AppBar edge, 0 left, 1 top, 2 right, 3 bottom |
| `PanelThickness` | Primary taskbar depth in logical pixels, measured independently of LUI reservations |
| `SmallButtons` | 0 always, 1 never, 2 when full |
| `SystemLight` | 0 dark, 1 light |
| `PanelTint` | RGB integer when the system taskbar tint is enabled |
| `Accent` | RGB integer from the Windows accent swatch |

The host uses `ABM_GETTASKBARPOS` for geometry and coalesces registry and
window notifications. Scripts cannot specify registry paths. The companion
app supports both horizontal edges, treats 40–56 logical pixels as usable
system depths and supplies its own palette and fallbacks in Luau.

Windows sources include the [Reference for Windows 11 settings](https://learn.microsoft.com/en-us/windows/apps/develop/settings/settings-windows-11)
and [Windows 11设置参考](https://learn.microsoft.com/zh-cn/windows/apps/develop/settings/settings-windows-11).
The Japanese engineering note [Windows 11の新機能・レジストリまとめ](https://www.alpha.co.jp/blog/202107_01/)
discusses taskbar alignment. The host normalizes small-icon policy and user
values separately. The [Start Policy CSP](https://learn.microsoft.com/en-us/windows/client-management/mdm/policy-csp-start)
assigns 1 to overflow and 2 to never. The per-user `IconSizePreference`
encoding is reported in [Change Size of Taskbar Icons in Windows 11](https://www.elevenforum.com/t/change-size-of-taskbar-icons-in-windows-11.45/).
Treat registry-derived mappings as version-sensitive. The tested Windows
desktop had left alignment and no explicit icon-size value. Other variants
were exercised using service inputs in the dock tests.

## Optional desktop launchers

[DesktopLaunchers.json](../libraries/LuiWorkbench/DesktopLaunchers.json)
uses the native grant, a registered `DesktopWindows` inventory and Explorer.
It provides keys from the current user's Windows applications folder.
The application decides which launchers to pin and how to associate them
with its own UI. GTK registers unavailable responses for both optional services.

| Call | Result |
| --- | --- |
| `Match(WindowId)` | Opaque stable launcher key, or an empty string for an unrecognized or retired window |
| `Name(Key)` | Registered display name, or an empty string |
| `Icon(Key)` | 32 × 32 premultiplied BGRA bytes, or an empty string while loading or unavailable |
| `Launch(Key)` | 1 if the shell accepted the launch, 0 otherwise |
| `SystemTool(Role, Open)` | Pass false to query availability. Pass true to request the system monitor or panel preferences. |
| `Changed` | Re-query matches after a catalog change. With the applications declaration, listen for `IconsChanged` for images. |

The catalog loads on a background STA and examines up to 2,048 AppsFolder entries.
The host hashes registered AppUserModelIDs to 32 hexadecimal characters
and retains the shell parsing names internally. It prefers an exact app
identity and otherwise requires an unambiguous executable match. File
Explorer windows must match both the system executable and the folder
window class. This avoids selecting an unrelated folder shortcut. The
optional applications declaration also enables refresh and a read-only
watch of taskbar pin changes. A key can become unavailable after
uninstalling or changing an application's registration.

The basic launcher service only launches registered entries. With
`DesktopApplications` the host may also resolve a shell shortcut or retain
a local program from the supplemental sources or an observed external window.
The two fixed roles are
`SystemMonitor` and `PanelPreferences`. They map to Task Manager and the
Windows taskbar settings page. The script cannot provide a path, command
line or URI. Applications can reuse an existing instance on launch.

Implementation references include [Find the Application User Model ID of an installed app](https://learn.microsoft.com/en-us/windows/configuration/store/find-aumid),
[System.Link.TargetParsingPath](https://learn.microsoft.com/en-us/windows/win32/properties/props-system-link-targetparsingpath),
[IShellItemImageFactory：：GetImage](https://learn.microsoft.com/zh-cn/windows/win32/api/shobjidl_core/nf-shobjidl_core-ishellitemimagefactory-getimage)
and [Launch Windows Settings](https://learn.microsoft.com/en-us/windows/apps/develop/launch/launch-settings).

## Additional desktop services

These are optional host declarations in `libraries/LuiWorkbench`. Use a
matching runtime and host with an explicit native grant. Unavailable
providers return neutral values. The GTK fallback leaves desktop panels,
installed apps, shell shortcuts and thumbnails to the desktop environment.
The existing X11 inventory has its own capabilities.

| Declaration | Host responsibility | Consumer responsibility |
| --- | --- | --- |
| `DesktopApplications` | Catalog state, ordered pins where available, search, retained launcher identity, refresh and icon completion | Present the discovered entries, persist local choices, merge or hide pins |
| `DesktopDestinations` | Resolve shell-provided recent and frequent files for known app identities when user policy permits. Issue short-lived tokens and validate actions. | Choose categories, handle empty lists and clear tokens on dismissal |
| `DesktopPreviews` | Own up to 24 DWM thumbnail registrations. Resolve live inventory IDs and caller-owned window names. | Choose slots, logical client rectangles and fallback imagery. Clear registrations on dismissal. |
| `DesktopAttention` | Observe shell attention requests and report live window IDs when supported | Acknowledge activation and choose indicator style |
| `DesktopDrag` | Report external drag location and phase. Resolve an installed application key in an opted-in drop region. | Decide whether to dwell, switch, pin or ignore a drop |
| `DesktopSystem` | Provide time, date, connectivity, battery, volume, modifiers, wheel changes and a bounded set of OS actions | Choose which controls appear and how gestures map to commands |
| `DesktopWindowLayout` | Report the live display of a tracked window and submit individual placement requests | Choose target display, normalized bounds, ordering and membership |

With both launcher and application declarations enabled, `Status()` reports
-1 for unavailable, 0 for loading, 1 for a catalog with fallback pin discovery
and 2 for a parsed shell order. `Pinned()` and `Search(Query)` return keys
separated by newlines. Search returns at most 96 matches for a query of at
most 256 UTF-8 bytes. The shell's private pin-order data is a best-effort
input. The reader validates the complete bounded record before using it and
falls back to the direct pinned-shortcuts folder for unknown layouts. The
host keeps native paths, AppUserModelIDs and shortcut launch details out of
the application API. `Retain(Key)` can keep a validated local executable
under the user profile for a portable app. It accepts no caller-provided
path or argument string. Stale or ambiguous matches may be unavailable.

The Windows application catalog supplements AppsFolder, pins and retained
launchers with local desktop shortcuts, the two Start menu trees and
registered [App Paths](https://learn.microsoft.com/en-us/windows/win32/shell/app-registration).
The host examines up to 256 links at the top of each desktop, 2,048 per
Start menu tree through depth eight and 1,024 registry entries per hive.
Supplemental scanning stops at 2,816 catalog entries, leaving capacity
for newly observed programs up to 3,072 total. Added links must resolve
to a local executable via the stored path. No interactive link resolution
runs. The supplemental scan skips argument-bearing Windows Installer links
and links to selected command hosts with arguments. Established launcher
identities and ambiguous shell matches take precedence over inferred
executable associations.

Search uses display titles, executable filenames, known link aliases and
package names. Exact names lead, then prefixes and substrings. Shell and
file I/O run outside the query path. Folder and registry notifications
coalesce into a new snapshot. `Refresh()` also requests a rebuild. Keep
using the published catalog until `DesktopLaunchers.Changed`, then discard
cached results and retry any current query. A watch may be unavailable
on a redirected or newly created root. The catalog is for launching apps.
It does not index documents or walk arbitrary disk locations.

System actions are fixed roles. A query with `Open=false` performs no
action. Windows delegates selected roles to predefined keyboard shortcuts
or Settings pages. Execution requires a foreground surface owned by the
caller. Audio actions can also be invoked over its surface to handle wheel
events. The API gives scripts no general input injection method. Document
lists use the Windows API for recent and frequent destinations. Custom
application tasks and private notification icons remain outside the API.

With the layout declaration, `DesktopWindows.Read` can include `Display`.
Display ordinals start at 1 for the primary, then follow monitor geometry.
Treat them as a current snapshot. `Move(Id, Display)` preserves size where
possible. `Tile(Id, Display, Left, Top, Right, Bottom)` takes finite normalized
work-area edges satisfying `0 <= Left < Right <= 1` and
`0 <= Top < Bottom <= 1`. The host checks identity and capabilities again
and rounds shared edges once. Minimized windows are excluded. A result of
`Requested` describes dispatch. The application may constrain its size.

## Display preferences and shell launchers

`DesktopPreferences.Read("AllDisplays")` reports the Windows multi-display
taskbar preference. `CombineSecondary` reports its secondary combining mode,
falling back to the primary value. A consumer selects the displays, creates
one window per panel and may reassign an owned popup with
`DesktopWindowMetrics.Own` before showing it. Window discovery and application
identity remain independent of the number of views.

On Windows, `DesktopSystem.WatchLauncher(Owner, Enabled)` returns 1 to
acknowledge a registered AppBar's opt-in. Unsupported hosts return 0.
`LauncherChanged(PanelId, Visible)` reports 1 when Start or Windows Search
occupies the foreground on that panel's monitor and 0 on dismissal. The
host temporarily raises the opted-in panel without activation, including
during fullscreen presentation. The consumer chooses whether to expose
a retracted panel and when to retract. Windows retains global key handling.
Recognition depends on the Windows shell package identities. The service
does not expose process IDs, executable paths or keyboard events.

## Guarded Windows taskbar handoff

`DesktopEdge.json` exposes a retractable reserved panel by itself.
`DesktopShell.json` declares both `DesktopShell` and `DesktopEdge`, so use
only one of these declarations. The shell integration additionally needs a
visible, registered `DesktopPanel` and the matching native
`LuiShellGuard.exe` alongside the WinUI host. Without a helper,
`Watch(Owner, true)` returns 0. An ordinary panel remains usable.

1. The consumer opts in after the panel is visible. Opt-in alone changes
   no Explorer window. Handoff starts only on an explicit `Command` or a
   separate helper invocation. The first successful `Watch` establishes the
   controller. Enroll any additional visible panels with the same method
   before handoff. Use the controller for `Command`, `Accept` and `Read`.
   A process has one controller and up to 32 panels on distinct monitors.
2. `DesktopShell.Changed` requests mode 0 for companion, 1 for fixed bottom,
   or 2 for retractable bottom. The consumer reserves the appropriate edge,
   configures `DesktopEdge` on every participant and calls `Accept(Owner, Mode)`.
   Rejecting with
   mode 0 cancels the request. The watcher checks the shell process, display,
   panel ownership and full-width bottom position of every participant
   before hiding any matched Explorer bars. Return to companion mode before
   changing participants.
3. `DesktopEdge.Configure(Owner, Pixels, Exposed)` uses 0 for normal
   reservation or 1–16 physical pixels for a persistent reveal strip.
   The host clips the retracted window to the display. Opening the surface
   keeps that strip's reservation. `Pointer` and `Changed` include owned
   popup windows. Luau decides when to reveal, hold or retract.
4. In an active mode the host requests a `Heartbeat` at intervals of at
   least 750 ms on the panel pump. A responsive consumer renews its current
   mode with `Accept`. Only the acknowledgment updates the active lease.
   `Read` fields 0–3 report accepted mode, hidden state, recovery hotkey
   registration and latest failure code respectively.
5. The independent native process monitors panel loss, process exit,
   monitor changes and missed heartbeats. The lease expires after five
   seconds. If the watcher disappears the host requests recovery after
   3.5 seconds without a heartbeat. Ctrl+Alt+Shift+F11 is reserved only
   during an active handoff if Windows grants registration. Run
   `LuiShellGuard.exe enable` to restore Explorer even when neither process
   is running. The helper requires no project, CLR or WinUI deployment.

The session-local handshake carries no persistent setting. The helper
changes visibility of the matching Explorer windows with asynchronous Win32
calls. It never kills Explorer, writes a shell policy, changes Windows
auto-hide or sets the global work area. In emergency recovery without a
watcher the original monitor may be unknown, so the helper can show any
hidden taskbar window belonging to the verified shell process. The window
classes and their behavior are implementation details. An Explorer restart
or topology mismatch ends the handoff. An edge still reserved for another
bar can prevent it.

Build the standalone target on a Windows build worker with the corresponding
Windows SDK. Pass the resulting absolute executable path as the
`LuiShellGuard` MSBuild property when producing the host. The helper uses
the static MSVC runtime. The following commands run on the worker.

```powershell
cmake -S backends/winui3/ShellGuard -B build/ShellGuard -G "Visual Studio 17 2022" -A x64
cmake --build build/ShellGuard --config Release --parallel 2 --target LuiShellGuard
$Helper = (Resolve-Path build/ShellGuard/Release/LuiShellGuard.exe).Path
# Include "-p:LuiShellGuard=$Helper" in the normal WinUI build or publish command.
```

References include [Using Application Desktop Toolbars](https://learn.microsoft.com/en-us/windows/desktop/shell/application-desktop-toolbars),
[RegisterHotKey](https://learn.microsoft.com/en-us/windows/desktop/api/winuser/nf-winuser-registerhotkey),
[DWM サムネイルの概要](https://learn.microsoft.com/ja-jp/windows/win32/dwm/thumbnail-ovw)
and [IApplicationDocumentLists::GetList](https://learn.microsoft.com/en-us/windows/desktop/api/shobjidl_core/nf-shobjidl_core-iapplicationdocumentlists-getlist).
