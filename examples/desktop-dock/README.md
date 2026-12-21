# Desktop Dock

The dock groups live windows across applications. Select a window and a group
and choose **Assign to group**, or drag a window row onto a group heading.
Choose **Clear assignment** to resume automatic classification. Select a group
heading again to collapse or expand it. **New subgroup** and **Temporary group**
use the selected group as their parent. Select **Inbox** for a top-level group.

Named group structure, collapse state and the automatic grouping preference
are saved in the dock's app storage. Temporary groups, their subgroups and
manual placements live for the current session. Window titles and session IDs
are omitted from saved data.

## Run from source

Stage the example with the repository's library stager. Use a WinUI or GTK
host built from this revision.

```text
python -B scripts/Stage-LibraryExample.py --example desktop-dock --output build/desktop-dock
lui run build/desktop-dock/lui.json --mode project --host <host-path> --allow-native true
```

The host requires both the project sidecar and the operator's existing
`--allow-native` grant before observing or controlling external windows. With
no grant, the dock opens with **Denied** inventory. GTK uses XCB in an X11
session with an EWMH window manager. Native Wayland and GTK builds without XCB
report **Unsupported**.

## Experimental host contract

`DesktopWindows:Read(After)` returns JSON. Start with `After = 0`.
`Changed(Revision)` signals that a newer read is available. A reset replaces
the local inventory with `Upsert`. A delta applies `Removed` IDs followed by
`Upsert` records. Store the resulting `Revision` as the next cursor. The host
retains one delta and sends a fresh snapshot when a consumer falls behind.

Each record has an opaque session ID and observed active and minimized state.
Title, application identity and class can be absent. Windows derives application
identity from the executable basename when accessible. X11 uses WM_CLASS.
The inventory is bounded at 256 native candidates or rows, depending on the
provider. A truncated inventory reports **Partial**.

`Request(Id, Action)` accepts `Activate`, `Minimize` and `Restore`. Results
include `Requested`, `Applied`, `Unchanged`, `RestoreFirst`, `Closed`,
`Unsupported`, `Denied`, `Unavailable` and `Unconfirmed`. `Requested`
means submitted to the operating system. Read later inventory to observe the
outcome. The backend checks current native identity and retires IDs on
observed destruction. Asynchronous desktop events leave a race between the
last identity check and the native request.

`Icon(Id)` returns 16 × 16 premultiplied BGRA pixels or an empty string when
the provider has no icon. Consumers can create a LUI image with
`AssetService:FromPixels` and release it when the window retires.

This example runs as a companion window. Explorer and existing Linux panels
remain under their desktop's control. AppBar placement, workspace services,
installed application discovery, previews and layout restoration are future
work. Source implementations await remote build and live desktop qualification.
