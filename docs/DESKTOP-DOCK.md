# A desktop dock with user-defined window groups

Research proposal, 17 December 2026.

The first implementation is an opt-in owner-host `DesktopWindows` service and
a companion dock. The example provides individual activation, minimize and
restore, manual assignment, application grouping, nested groups and temporary
groups. The Windows host has been built and exercised with the standalone
dock on a three-monitor Windows desktop. The GTK X11 adapter remains
unqualified on a live desktop. See the
[example guide](../examples/desktop-dock/README.md) for the experimental
contract, launch instructions and coverage limits. The standalone app also
uses the optional [DesktopPanel service](WORKBENCH-PRESENTATION.md#optional-edge-reservations)
on Windows. The optional [guarded handoff](WORKBENCH-PRESENTATION.md#guarded-windows-taskbar-handoff)
can temporarily hide a Windows taskbar. Explorer remains the session shell.

The standalone LUI Taskbar project builds on these bindings. It owns the
group strip, expanded views, grouping rules and batch actions in Luau.
`DesktopPlacement.AlignBottom` aligns a caller-owned window within the
current monitor's work area on Windows. It reserves no screen space.
GTK reports placement as unsupported and leaves the compositor in control.
The standalone app can also opt into [DesktopSurface and DesktopWindowMetrics](WORKBENCH-PRESENTATION.md#optional-desktop-window-presentation)
for a borderless owner, monitor selection and an independently positioned
transient. The separate `DesktopWindowIcons` declaration enables larger icons
while preserving the original `DesktopWindows` method set. Luau owns the
compact strip, overflow, anchor and dismissal policy. It requests a full
horizontal edge on the chosen display through `DesktopPanel.Reserve`. The host
negotiates space with Explorer, and the app uses floating placement if
registration is unavailable.
These operations confer no shell replacement capability.

### Current Windows implementation

The 18 December app reads [desktop preferences and launchers](WORKBENCH-PRESENTATION.md#optional-desktop-preferences).
LUI reports alignment, horizontal edge, thickness, appearance, combining
and supported shell features. Luau chooses the layout and persists overrides.
Explorer owns its pins and settings. LUI reads them, while the app stores
local pins, hidden imported pins and order in its own profile.

The standalone app starts as a companion. Explicit handoff on a Windows
monitor requires a registered AppBar and an independent native watcher.
The dock chooses fixed or retractable placement, drives its own reveal and
dismissal policy, and acknowledges health requests. The host reserves
the edge and monitors the watcher. The watcher owns temporary visibility
of the original bar and restores it on exit or loss of responsiveness.
The guard can also restore Explorer without a running app. This has been
tested with Windows auto-hide enabled on the primary display of a
three-monitor PC. Restarting Explorer, changing topology under load and
a Windows taskbar with auto-hide off are unqualified.

The optional `DesktopWindowLayout` declaration adds a live display number
and normalized work-area placement. The app chooses membership, tile
boundaries and which windows to skip. The host validates each window
generation and capability again. Desktop shortcuts, document destinations,
DWM previews and system commands have separate opt-in services. The host
provides no taskbar grouping model or taskbar-specific renderer.

The existing `DesktopWindows` binding accepts additional action names with
state and capability fields in each window record. Older callers can continue
using `Read`, `Changed`, `Request` and `Icon` unchanged.

| Action | Condition on the current record | Windows implementation |
| --- | --- | --- |
| `Activate` | `CanActivate` and visible | Request foreground activation |
| `Minimize`, `Restore` | `CanMinimize`, `CanRestore` | Asynchronous minimize or restore |
| `Maximize`, `RestoreDown` | `CanMaximize`, `Maximized` | Asynchronous maximize or leave maximized state |
| `TileLeft`, `TileRight` | `CanArrange` | Set a resizable window's normal bounds to half of its work area |
| `NextDisplay` | `CanMoveDisplay` | Move to the next display in monitor order, wrapping at the end |
| `Close` | `CanClose` | Post a cooperative `WM_CLOSE` request |

`Active` reports the current foreground. When the host receives foreground,
`WasActive` identifies the last tracked external window to hold it. A press
can change focus before WinUI invokes the button. The dock uses these two
facts to choose minimize, activate or restore. Retirement and inventory
overflow invalidate the previous identity. The host rechecks the native
window and its identity before acting. A requested close can be vetoed and
window placement can be constrained by the target application.

The half-screen operations use workspace coordinates. They do not create a
Windows Snap group. The relevant system contracts are
[WINDOWPLACEMENT](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-windowplacement),
[ShowWindow](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-showwindow)
and [WM_CLOSE](https://learn.microsoft.com/en-us/windows/win32/winmsg/wm-close).
The GTK adapter advertises the controls it can perform. Callers should omit
operations when their capability is absent or false.

WinUI observes handled pointer events on buttons. When a control owns the
press, ancestor frames skip acquisition and an existing capture is reused.
The application owns the drag threshold, insertion line, progress indicator,
hold time, temporary group creation, cancellation and suppression of a
button click following a drag. This separation also supports non-dock
interfaces that need captured movement across neighboring controls.
See [UIElement.PointerPressed](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.uielement.pointerpressed),
[UIElement.PointerMoved イベント](https://learn.microsoft.com/ja-jp/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.uielement.pointermoved?view=windows-app-sdk-1.6)
and [事件和路由事件概述](https://learn.microsoft.com/zh-cn/windows/uwp/xaml-platform/events-and-routed-events-overview).

Ship the first version as a companion to the existing desktop. A user should be
able to put a particular editor, terminal and browser window in Development,
leave a second terminal in Infrastructure, and switch between those tasks
without changing the system taskbar. This works even in an ordinary window
when the desktop permits window discovery but lacks panel placement.

## Ownership

| Concern | LUI platform | Dock developer |
| --- | --- | --- |
| Inventory | Enumerate external windows, reconcile changes, invalidate stale references, expose available metadata and its provenance | Choose which windows to show, filters, sorting and treatment of dialogs |
| Identity | Supply session-scoped window references and optional app identity, class, title, icon, executable, output, workspace and state | Choose fallback keys, grouping rules and persistence. One process can own several unrelated windows |
| Interaction | Request individual operations, observe results, report denial or missing support | Decide click behavior, group membership, batch order, partial-failure UX and undo |
| Presentation | Own native panel surfaces, work-area negotiation, scale, focus, fullscreen behavior and preview lifetimes | Design buttons, drag targets, counts, menus, keyboard navigation, accessibility labels and preview policy |
| Projects | Provide structured inputs and a lifecycle for trusted integrations | Integrate editors, terminals or launchers, map workspace IDs to projects and resolve ambiguity |
| Shell changes | Provide reversible native operations and independent recovery if a replacement mode is qualified | Offer explicit opt-in, explain tradeoffs, expose restore and decide which shell functions the product covers |

Keep grouping a first-class **Luau application model**. Extract a reusable
library if another app needs it. Existing [DockHost](../libraries/LuiWorkbench/README.md)
arranges panels inside LUI windows. External windows remain owned by their
applications. Never reparent them or represent them as LUI child Instances.

## Proposed contract

Separate three optional capabilities. Names below are illustrative.

* **DesktopWindows** supplies an initial snapshot and ordered deltas from the
  same revision, plus per-window capabilities such as Activate, Minimize,
  Restore, MoveToOutput and Preview. Detect gaps and resnapshot. Coalesce title
  and geometry churn, preserve closure, and avoid continuous enumeration.
* **DesktopPanel** attaches an edge and output request to a LUI Window.
  Return the actual rectangle, effective scale and reservation status. A
  floating window is an explicit fallback. Surface loss releases reservations.
* **ShellReplacement** is a separate, restricted host feature. A panel or
  inventory grant must never imply permission to change someone else's panel.
  Exclude this feature from the first release.

The review also identified independent future services for displays, virtual
workspaces and installed applications. A layout manager could compose those
services with individual window placement requests. The application would
own layout policy and report partial results to the user.

Follow [runtime ownership](ARCHITECTURE.md) and [native service lifetimes](NATIVE-SERVICES.md).
Use an owned provider for inventory and requests, with backend integration for
surfaces, messages and previews. The experimental v2 ABI is a candidate for
provider work. Validate its event transport separately. Queue bounded updates
onto the VM owner. Disconnect hooks and retire previews on generation change.
Revalidate opaque references before every action, including after native ID
reuse. Never persist HWNDs, XIDs, PIDs or Wayland objects as group rules.

Require explicit host grants for external observation and control. Make titles,
paths and previews optional, keep them out of default logs and saved layouts,
and use synthetic data in editor preview and headless tests. A missing field is
unknown. Do not infer project identity from a process working directory or
collect command lines by default.

## Group semantics for the first app

1. Use stable group IDs and a single-parent tree. Reject cycles. Count distinct
   live descendant windows, excluding pinned launchers. Collapse changes only
   presentation. Removing a group returns its windows to the parent or inbox.
2. Give each window one primary placement. Suggested precedence is manual drag,
   explicit project association, ordered user rules, app identity, then inbox.
   A manual override survives title changes until cleared or the window closes.
   Allow disposable groups at any level. Persist named groups, ordering and
   explicit rules. Discard temporary membership when the session ends.
3. Run trusted Luau classifiers over copied records on relevant changes. Return
   a group ID or nil. Handle errors as no match and bound processing per update.
   Prefer an editor-reported workspace ID over a title heuristic. When a window
   contains tabs from several projects, ask for manual placement or leave it
   unclassified. Window APIs alone cannot split tabs.
4. Snapshot members before a batch. Record only windows actually minimized by
   the dock. Restore those still minimized from that operation, preserving
   prior maximization where possible. Respect later user changes. Activate only
   the selected member. For a move, preserve relative layout where supported,
   clamp to the destination work area and account for scale. Report outcomes
   individually, including Closed, Denied, Unsupported and Unconfirmed.

For example, minimizing Development with eight members, two already minimized
and one denied, yields five restore candidates. A subsequent restore must leave
the original two alone. No batch is atomic.

## Windows findings

* Seed from [EnumWindows](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-enumwindows)
  and reconcile using out-of-context [SetWinEventHook](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwineventhook).
  Install hooks before enumeration and reconcile queued changes. Account for
  message pumping, reentrancy, owned dialogs, cloaked windows and the dock
  itself. Enumeration has desktop-app limits. Use [System.AppUserModel.ID](https://learn.microsoft.com/en-us/windows/desktop/properties/props-system-appusermodel-id)
  when available. It is one classification input.
* [SetForegroundWindow](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setforegroundwindow)
  can be denied. Avoid focus-stealing retries. [DwmRegisterThumbnail](https://learn.microsoft.com/en-us/windows/win32/api/dwmapi/nf-dwmregisterthumbnail)
  requires a suitable top-level destination owned by the caller or the desktop.
  Prototype composition against WinUI before promising previews in arbitrary controls.
* Microsoft’s [Using Application Desktop Toolbars](https://learn.microsoft.com/en-us/windows/win32/shell/application-desktop-toolbars)
  and [アプリケーション デスクトップ ツール バーの使用](https://learn.microsoft.com/ja-jp/windows/win32/shell/application-desktop-toolbars)
  describe negotiation with existing bars. Register with ABM_NEW, query with
  ABM_QUERYPOS, adjust thickness, commit ABM_SETPOS and move to the approved
  rectangle. Handle ABN_POSCHANGED, activation, position and fullscreen
  notifications. Send ABM_REMOVE on teardown. Reconcile registrations after
  [TaskbarCreated](https://learn.microsoft.com/en-us/windows/win32/shell/taskbar)
  and display changes.
* Hiding Shell_TrayWnd and Shell_SecondaryTrayWnd is an Explorer workaround.
  Visibility alone gives no guarantee of released work area. [ABM_SETSTATE 消息](https://learn.microsoft.com/zh-cn/windows/win32/shell/abm-setstate)
  controls Windows taskbar state including auto-hide. It does not transfer
  ownership. [Assigned Access configuration](https://learn.microsoft.com/en-us/windows/configuration/assigned-access/configuration-file)
  provides ShowTaskbar for restricted deployments.
* [Seelen UI issue 1968](https://github.com/eythaann/Seelen-UI/issues/1968)
  reports an Explorer crash during repeated hiding on Windows 10. This is a
  field report, not a reproduced LUI result. Avoid a hide loop. Before any
  opt-in experiment, start an independent same-session recovery process, record
  prior state, verify the new panel works and provide an emergency restore.
  Recover on exit, crash or timeout. Restore only changes still owned by the
  session, rediscover recreated bars and stop on conflict. Keep Explorer alive.
  Leave Start, tray, notifications and shell shortcuts outside the initial scope.

## Linux equivalents

| Session | Panel and reserved area | Window inventory and actions |
| --- | --- | --- |
| X11 with EWMH | Request _NET_WM_WINDOW_TYPE_DOCK and _NET_WM_STRUT_PARTIAL in root coordinates. Check actual maximized bounds on uneven monitor layouts | Inspect _NET_SUPPORTED, _NET_CLIENT_LIST, active window, desktop, WM_CLASS and skip-taskbar hints. Observe property changes. Request activation and moves through the WM and iconification through ICCCM. Verify resulting state |
| Wayland with layer shell | GTK4 layer shell per output, anchored edge and exclusive zone. Negotiate before mapping the surface | Probe independently. ext-foreign-toplevel-list-v1 offers discovery, title, app ID and identifier. wlr-foreign-toplevel-management can additionally request activation and minimization. Neither guarantees arbitrary monitor moves |
| KDE Plasma Wayland | Layer shell is a candidate. Let the user configure the existing Plasma panel | Probe protocols first. Evaluate a Plasma-side TasksModel integration for missing actions, with a separately maintained bridge |
| GNOME Wayland | Stock GNOME lacks layer shell. Use a normal app window or an optional Shell extension for panel integration | Evaluate a version-qualified Shell extension for inventory and actions. Without a provider, offer saved launchers and project groups only |

XWayland sees only its X clients. Report partial coverage explicitly. A live
window count is unknown when enumeration is unavailable. Never show a false
zero. Do not silently disable a desktop panel or assume a universal Linux
equivalent to hiding Explorer. A user-managed panel change is sufficient.

Protocol and implementation references:

* EWMH [Root Window Properties](https://specifications.freedesktop.org/wm/latest/ar01s03.html)
  and [Application Window Properties](https://specifications.freedesktop.org/wm/latest/ar01s05.html).
* [gtk4-layer-shell](https://github.com/wmww/gtk4-layer-shell) lists compositor
  support. [wlr layer shell](https://wayland.app/protocols/wlr-layer-shell-unstable-v1)
  defines exclusive zones.
* [Foreign toplevel list](https://wayland.app/protocols/ext-foreign-toplevel-list-v1),
  [wlr foreign toplevel management](https://wayland.app/protocols/wlr-foreign-toplevel-management-unstable-v1)
  and [Waybar taskbar.cpp](https://github.com/Alexays/Waybar/blob/master/src/modules/wlr/taskbar.cpp)
  distinguish protocol capabilities from an actual client implementation.
* [Plasma TasksModel](https://github.com/KDE/plasma-workspace/blob/master/libtaskmanager/tasksmodel.h)
  and [GNOME Window List](https://extensions.gnome.org/extension/602/window-list/)
  illustrate desktop-specific paths. Neither establishes a portable GTK API.

## Qualification order

1. Exercise the Luau model with synthetic events for duplicate titles, reused
   IDs, nested groups, disconnects, rule conflicts, partial batches and reload.
2. Start live inventory and activation on [LUI’s existing Windows and Xfce X11 profiles](PLATFORMS.md).
   Compare against a known window set. Measure missed events, idle CPU, queue
   depth and event-to-render latency under title churn. Verify hook cleanup.
3. Add edge reservation and group actions. Check maximized work area before,
   during and after docking, mixed DPI, hotplug, fullscreen games and keyboard
   focus. Test Wayland discovery-only, management and no-protocol sessions
   separately. Record compositor, version and advertised protocols.
4. Only trial Windows replacement in an isolated interactive test session.
   Test Explorer restart, forced dock termination, hung UI, user settings
   changes and watchdog recovery with auto-hide both on and off. Require one
   reservation per intended edge and recovery without a stranded desktop.
   Keep companion mode available if any check fails.
