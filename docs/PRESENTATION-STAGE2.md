# Presentation and developer experience: Stage 2

December 8 follow-through: the [PRI-only corrected native pair](NATIVE-WINUI-RESOURCE-CLOSURE.md) passes WinUI mapping/event and Gallery/Settings appearance checks with native captures. The [subsequent repeatability report](NATIVE-PRESENTATION-REPEAT.md) adds lifecycle, lower-content/reset checks and reproducible packaging validation. Three of twelve unchanged-binary Windows pairs breach the existing budget; presentation qualification remains open. Original failures and December 7 observations below are preserved historical results. The missing pinned source SDK is separate from prebuilt execution.

Observed December 7, 2026, America/New_York. The initial appearance vertical
slice is implemented in source. Native qualification is **partial**, with Windows
desktop/toolchain blockers and an open GTK owner-mutation p95 regression gate.
No release was published and no platform qualification is claimed.

## Implemented contract

[ADR 0096](decisions/0096-appearance-contract.md) remains the authority. The
runtime default is Legacy. Native delegates omitted styles to the toolkit;
Portable supplies the initial semantic palette and control theme. Window policy,
System/Light/Dark mode, Comfortable/Compact density, 16 color roles, six typography
roles and nine font weights are reflected, declared and documented. TextButton
supports Standard, Primary, Secondary, Destructive, Ghost and Outline. TextLabel
and TextBox retain Standard. Disabled, pressed, hover and focus remain independent
interaction/behavioral state.

The existing style pipeline now keeps authored declarations in StyleProperties,
resolves inherited declarations, semantic bindings, control/variant rules,
delegation and compatibility defaults, and projects only changed output. Nil and
explicit zero remain distinct. ResetStyle removes local declarations and related
color bindings. Version 1 window themes are validated atomically, copied, bounded
to the fixed vocabulary and returned as immutable snapshots. Unknown fields,
malformed colors, metatables, cycles, embedded-NUL keys and unsupported versions
are refused through normal nonmodal errors.

WinUI clears local dependency properties for delegation and supplies scoped
native template resources for colors/states. GTK removes overrides and uses
per-control theme providers plus scoped CSS, including the toolkit's internal
label/editor subtree. GTK window modes must override the GtkSettings provider
at SETTINGS+1 priority, below application/user declarations. Attaching at THEME+1
left dark checkbox labels using light colors; native tests now cover this and
creation of controls after a dark-mode switch. The implementation uses the
[GTK theme loader](https://docs.gtk.org/gtk4/method.CssProvider.load_named.html)
and [context-scoped providers](https://docs.gtk.org/gtk4/method.StyleContext.add_provider.html)
available in the tested GTK 4.14.5; it requires neither libadwaita nor GTK 4.16 CSS
variables. Later GTK deprecations require a future compatibility pass.

Ordinary native feedback needs no application Luau callbacks or per-frame style
writes. System high contrast delegates decorative colors to native resources;
native focus remains independent. Headless resolution adds no presentation
dependency. The additive pre-start Lui_SetAppearanceSupportV1 admission and
Supports("AppearanceProfiles") distinguish implementing adapters from unsupported
ones; browser/mobile adapters refuse the new policies and extended weights.
This capability reports implementation, not qualification. The extension ABI,
layout authority and ownership/lifecycle contracts are unchanged.

The existing granted inspector exposes authored/resolved values, Local,
Inherited, Theme, Platform, LegacyDefault and Accessibility sources, semantic
tokens, effective mode/density and interaction state. Active state rules report
their effective token (for example Disabled/Surface rather than Primary/Accent).
Sensitive nodes omit appearance details; ungranted previews do not export them.
Existing snapshot bounds remain enforced.

## Examples and layout limits

[Gallery](../examples/gallery/README.md) demonstrates switching, typography,
variants, native interaction, retained input, explicit overrides and reset.
[Settings](../examples/settings/README.md) is an initial public-API reference with
mode/density preferences, labeled inputs, required-field validation, apply and
restore-defaults actions. Preferences are session-only; the example performs no
network or filesystem operations. The original Gallery is byte-preserved as
Legacy.luau, SHA256
`8ad950ecc8348cd859d29e9146346c72f480c9a2c35a6cf849699416dab1ecd7`.

Both examples use existing list, padding, frame and scrolling capabilities.
Row heights, fractional button widths and canvas extents remain explicit. Narrow
windows, long translations and increased text scale can clip. Intrinsic text
measurement, automatic canvas/content sizing and flexible distribution are not
implemented or concealed by application resize handlers. Compact changes
theme-provided content padding; it does not resize explicit geometry or qualify
smaller accessible targets.

## Verification evidence

Baseline source is public `9a6cabde501eb3c221f6cb97e2c6e0dcd583fb90`.
Original runtime/backend binaries were built and retained before candidate
comparison. Candidate is the uncommitted Stage 2 working tree, not a released SDK.
Raw artifacts, binary/fixture hashes, reports and screenshots are under ignored
`build/presentation/Stage2/`; FinalEvidence, FinalPerformance and the earlier GTK
evidence archives retain the exact inputs. FinalEvidence contains the final
runtime/GTK captures and Windows test logs; FinalPerformance contains its matched
shared/process measurements. FinalEvidence/Inputs.json inventories binaries,
fixtures and candidate source hashes. Historical release measurements are not used
as native evidence.

| Check | Actual result |
| --- | --- |
| Windows shared runtime | Layout (including geometry facts), Theme, Appearance, 30 normalized appearance design cases, Conformance, Text, Collection, Privacy and WindowLifecycle passed |
| Linux candidate | Appearance, AppearanceDesign, GtkAppearance and existing Gtk backend CTests passed |
| Design oracle | 30 original normalized Python cases passed; C++ replays production property-selection, role and state primitives; public integration tests separately exercise actual resolver/setters |
| Public examples | Real-runtime recording checks passed for Gallery/Settings actions, validation, reset and retained controls/edit state |
| Strict Luau | Gallery Main, preserved Legacy and Settings Main: zero diagnostics |
| Generated files | Final reflection matches types/LUI.d.luau, types/schema.json and docs/API.md |
| Editor and website | 37 tests: 33 passed, four environment-dependent integration tests skipped |
| WinUI construction | Original and candidate compiled with available .NET 10.0.201, zero managed warnings/errors; pinned 10.0.402 absent, so pinned qualification remains blocked |
| GTK native functionality | Actual GtkWidgetPaintable/GSK PNGs; retained widget identity, text, focus, selection, multiline buffer Undo/Redo, light/dark switching, high contrast and dark internal-label tests passed |
| Legacy native appearance | Matched GTK 780x760 RGB captures: zero changed pixels in all recorded final pairs |

The GTK environment was Ubuntu 24.04 x64 in the owned Docker worker, GTK 4.14.5,
X11/Xvfb, Cairo software renderer, scale 1, WSL2 kernel
6.18.58.1-microsoft-standard-WSL2. Native Gallery and Settings captures include
initial, NativeLight, NativeDark, PortableLight, PortableDark, HighContrast and
lower-content views. Visual review checked real control pixels, legibility,
typography, variants, focus/selection and the corrected dark checkbox labels.
These are toolkit pixels in an isolated display, not inspector renderings or
physical-display evidence. Synthetic selection and programmatic focus do not
qualify real keyboard/pointer, IME or assistive-technology use.

The Windows console attempt refused to take focus because six other application
windows were active. A separate desktop without switching or global input exited
before producing a native report (`-1073741189`). This failure is retained; no
Windows baseline/candidate native screenshots, first-visible-window timings or
editing-state qualification resulted. The existing Linux SSH worker also timed
out; isolated GTK evidence was recovered through the Windows Docker worker.

## Performance observations and remaining gate

Use the [Stage 0 budgets](PRESENTATION-BASELINE.md), including the absolute
0.2 ms owner p95 allowance. Three alternating matched recording runs and three
15-sample no-widget process-start pairs used the same original/candidate fixtures
and unchanged Preview.5 headless host. Recording timings include Python FFI,
compilation/dispatch and callbacks. They are not native presentation timings.
Raw distributions retain medians/p95/max; the native harness additionally records
200 mutation samples per run and p99 in the comparison summary.

The revision cache avoids resolving/serializing styles on geometry-only resize
and repeated identical authored assignments. Palette resolution is shared per
window/revision. Canonical numeric fallback encoding corrects the default-integer
versus authored-double discrepancy: first explicit TextSize=14 now causes zero
style writes instead of one, while its getter/provenance remain explicitly
authored. A real changed font declaration still invalidates styles globally.
This conservative invalidation is a measured remaining optimization target.

Shared observations are approximately: unchanged assignment 0.14 to 0.006 ms
median; resize 0.13 to 0.016 ms; changed TextSize 0.14 to 0.22 ms. The changed-font
path regresses substantially in percentage terms, while its p95 increase remains
below 0.2 ms in all matched final recording pairs. Idle pump medians stay around
0.0006 ms; zero repeated style projections are asserted. No theme polling or new
timer is introduced. Three process-start pairs stayed inside max(10%, 2 ms).
Warm in-process construction remains noisy and is not first native visibility.

Native GTK mutation admission includes Luau work plus a native Pump, not completed
paint. Medians improved from roughly 0.23 to 0.21 ms, but tails did not improve
consistently. An initial batch exceeded the 0.2 ms p95-increase gate once; a quiet
repeat exceeded it in all three pairs (+0.444, +0.334 and +0.359 ms). Investigation
removed an unnecessary GtkSettings lookup on every default Legacy projection.
The subsequent batch still exceeded the gate once (+0.358 ms), with the other
two differences +0.095 and -0.360 ms. After the final input-validation rebuild,
all three pairs were within budget (p95 differences -0.383, -0.250 and -0.291 ms).
Those final passing pairs do **not** establish the cause of the earlier breaches.
Retain an open GTK tail-latency gate, preserve every batch, and separate resolver,
native projection and event/frame processing before attributing the remaining
cost. Do not select only passing pairs or raise the budget.

| Final matched pair | GTK baseline/candidate p95 (ms) | No-widget baseline/candidate median (ms) |
| --- | --- | --- |
| 1 | 0.713 / 0.330 | 24.261 / 23.928 |
| 2 | 0.623 / 0.373 | 24.247 / 24.205 |
| 3 | 0.597 / 0.306 | 23.785 / 23.861 |

Node size on the matched Windows build increased from 1424 to 1480 bytes (+56,
3.9%); geometry facts remain one byte and existing geometry field offsets remain
unchanged. This is structural allocation evidence, not steady-state process
memory. Native working set/private bytes, resource-growth stress, three five-second
idle samples, first native visibility, physical paint latency and the complete
scale/theme/input/accessibility matrix remain unmeasured or incomplete.

Builds used the existing remote worker caches, two native compile jobs and two
Docker CPUs/6 GiB, with at most four compile jobs on a 24-logical-CPU worker.
The owned workspace/build/artifact directories use the suffix
LUIAppearanceStage2-20261207 under C:\Sandbox\Codex. The named GTK build volume
is retained for incremental reuse. Only task-owned qualification launchers and
the task container are cleaned up; unrelated workloads remain untouched.

## Stage 3 recommendations

1. Close the GTK p95 regression with instrumented, matched native runs; retain
   burst results and distinguish owner response, event/frame work and paint.
   Narrow dependency invalidation for real style changes if the measurements
   support it, rather than adding a second theme scheduler.
2. Restore a dedicated Windows desktop and pinned .NET 10.0.402, capture the
   original baseline, then qualify candidate theme resources, editing/Undo/IME,
   focus, high contrast and lifecycle. Do not promote compile evidence to support.
3. Complete native memory/resource/idle/startup gates, scale 2, simultaneous
   differently themed windows, state combinations, keyboard/pointer navigation,
   accessibility metadata and human assistive-technology sessions.
4. Add intrinsic text measurement and content-aware sizing to the existing layout
   authority. Use Gallery and Settings clipping/text-scale cases as acceptance
   fixtures before broadening components or adding another reference application.

Generalized drawing, TweenService, rich text, advanced grid tracks, custom title
bars, material backgrounds and extensive shadows remain outside this stage.
