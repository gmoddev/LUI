# Presentation campaign baseline

This historical Stage 0/1 record establishes evidence and the appearance contract.
Its [preserved Gallery fixture](../examples/gallery/Legacy.luau) uses the original
APIs only. [Stage 2](PRESENTATION-STAGE2.md) records the implemented contract,
updated Gallery and recovered native evidence; the observations below retain
their original dates and scope.

## Evidence status (December 5, 2026, America/New_York)

Source baseline: public `9a6cabde501eb3c221f6cb97e2c6e0dcd583fb90`. The corresponding
style, layout, reflection, backend and library-manifest files match the reviewed
private snapshot `4512e4122382`. This is a source observation, not a new build proof.

| Gate | Current evidence | Status |
| --- | --- | --- |
| Source capability/default audit | Paths and inventory below | Complete |
| Existing-API Gallery | Native runnable fixture; headless execution/actions/geometry checked | Shared checks complete |
| Shared owner timing/projection baseline | Locally available Windows Preview.5 RC2 runtime, hash-recorded | Complete for this binary/scope |
| Windows native screenshots/startup/idle/memory | Configured build worker SSH timed out; no local foreground launch | Blocked, unmeasured |
| GTK native screenshots/startup/idle/memory | Configured Linux worker SSH timed out | Blocked, unmeasured |
| Keyboard/focus/scale/accessibility native matrix | Requires dedicated test desktops | Pending |
| Appearance decision and executable design cases | ADR 0096 and 30 normalized resolver cases | Complete as design; runtime conformance pending |

Stage 0 native qualification remains open until the blocked rows have actual
captures and measurements. Do not relabel this headless report as native evidence.
Historical Preview.5 closure figures do not replace matched campaign measurements.

## Reproducible shared probe

```powershell
python tests/presentation/Baseline.py --runtime <SDK>/Cli/LuiRuntime.dll --output build/presentation/Report.json
python tests/presentation/AppearanceContract.py
```

On Linux pass the built `libLuiRuntime.so` to the same Python probe. Python 3.12+
and the runtime's own dependencies are sufficient. No native backend is loaded.
Commands run from the repository root. Keep reports and screenshots in ignored
`build/presentation/`; retain a compact evidence summary in this document.

The recording backend captures `__Style` and shared logical bounds. It does not
render widgets, measure native fonts, create windows, inspect real input or change
system theme/settings. All edits are synthetic. The timings include Python FFI,
recording callbacks and, for script mutations, compilation/dispatch/flush. They
are not isolated C++ layout costs, process startup or physical presentation latency.

### Recorded Windows shared run

Python 3.12.6; Windows 11 build 26300; local SDK `0.1.0-preview.5-rc.2`.
Runtime SHA-256:
`ad0111a56e0071c366e4973f2a1d3558665907805c8acef2f65ed85eeb225d20`.
Gallery SHA-256:
`8ad950ecc8348cd859d29e9146346c72f480c9a2c35a6cf849699416dab1ecd7`.
Probe SHA-256:
`57dc3264894cab44530511c1e94f45ea96b3bd145487fe5705f5226bbe2bc5eb`.
The runtime hash matches its extracted SDK manifest inventory.
Source identity of this prebuilt runtime is not inferred from checkout HEAD.

| Owner operation | Samples after warm-up | Median ms | p95 ms |
| --- | ---: | ---: | ---: |
| New runtime + execute Gallery, DLL already loaded | 7 | 1.1066 | 1.8844 |
| Idle Pump + error query | 101 | 0.0006 | 0.0007 |
| Reassign authored `TextSize=14`, compile/dispatch/flush | 31 | 0.1381 | 0.1465 |
| Alternating native viewport ingress, 480/1024 wide, flush | 31 | 0.1315 | 0.1720 |
| Alternating `TextSize=14/16`, compile/dispatch/flush | 31 | 0.1418 | 0.1589 |

Eight shared checks pass: Gallery execution, save activation, text editing, theme
delivery, retained Instance identity, inherited styles, repeated-value projection
suppression and resize bounds. Light/Dark/HighContrast ingress preserves synthetic
input and creates/destroys no controls. Widths 480/780/1024 produce expected
parent-relative button bounds. Native focus, Undo and IME were not tested.
The Gallery also passes strict checking with the available LuiTypeCheck binary
against this checkout's generated `types/LUI.d.luau`, with zero diagnostics.

Idle and repeated authored assignment emit zero additional `__Style` updates.
The *first* explicit assignment of the default `TextSize=14` emits one update;
the current JSON path distinguishes default integer and authored double encoding.
Record this separately rather than claiming every equal-looking assignment is free.

These short probes are smoke baselines, not statistical release qualification.
Use matched worker runs below before enforcing native regression budgets.

## Source/default audit

| Area | Existing contract / limitation | Evidence |
| --- | --- | --- |
| Style | 13 shared style properties; four text properties inherit; only Normal/Bold weights | `ui/style/Style.cpp` |
| Shared defaults | Zero border/radius; Left/Top alignment; resolved 14/System/Normal text | `Style.cpp: Defaults` and `Project` |
| Authored provenance | Assigned values retained separately, but fully resolved JSON omits their sources | `Node::StyleProperties`, `LuiStyle::Project` |
| WinUI | Clears null color overrides; explicitly assigns border/radius/fonts/content alignment | `WinUIBackend.cs: ApplyStyle` |
| GTK | Per-widget CSS provider; reloads generated CSS including border/radius/fonts | `backends/gtk4/Backend.cpp: __Style` |
| Geometry | Local style facts affect opaque-rectangle classification | `runtime/internal/State.h: StyleGeometryValue` |
| Theme | CurrentTheme and ThemeChanged; no public semantic palette or profile contract | `runtime/reflection/Schema.cpp` |
| Layout | UDim geometry, constraints, padding, lists/grids; explicit canvas extents; no autosize/measure API | `ui/layout/Layout.cpp`, reflection |
| Optional UI | NumericInput public module with private Scope/State support | `libraries/LuiUI/Library.json` |
| Workbench | Existing commands/documents/workspace/docking; DockHost has its own Theme colors | `libraries/LuiWorkbench/Library.json`, `DockHost.luau` |
| Inspection | Logical tree/bounds and isolated inspector exist; no resolved style-source inspector | `runtime/preview/Snapshot.cpp`, `vscode/Inspector.html` |

Reflected concrete controls: Window, Frame, TextLabel, TextButton, TextBox,
CodeEditor, CheckBox, Slider, ProgressBar, ImageLabel, FrameSurface and
ScrollingFrame. Layout components: UIPadding, UIListLayout, UIGridLayout,
UISizeConstraint. Semantic icons, switch/radio/combo boxes, menu/tooltip primitives,
variants, rich text and automatic sizing are absent from this reflected snapshot.
CodeEditor styles remain capability-gated; presence in reflection is not blanket
native qualification. Image resources/atlases, virtualization and retained docking
already exist; do not commission replacements.

This audit covers the current checkout, its examples/libraries and the cited pinned
private snapshot. It does not establish that no downstream project or unmerged
branch has an implementation. Before assigning each new control, check the owning
application/branch and record whether to reuse, extract, adapt or implement it.

## Native capture and performance protocol

Run on dedicated worker desktops; never switch the user's desktop, force focus,
change their theme or inject input while they are using another application.
Missing libraries, timeout and test failures must stay in nonmodal structured logs.
Use `[LUI:PresentationBaseline]`. Stop only fixture-owned processes. Follow worker
load/lease instructions before builds or sustained benchmarks.

For each native run record source revision/dirty patch identity, fixture hash,
runtime/host binary hashes, SDK/configuration/compiler/toolkit, OS/architecture,
display server/renderer, scale, text scale, theme, display dimensions and monotonic
timing boundary. Raw captures use synthetic data only. Place screenshots and JSON
under `build/presentation/<Backend>/<RunId>/`; keep immutable summaries alongside
the campaign record. Log unavailable settings, rather than inventing coverage.

| Capture | Required matrix / artifact |
| --- | --- |
| Controls | Gallery at 780x760 logical client size; Light/Dark/HighContrast; scale 1/2 |
| Resize | 480x760 and 1024x760; record actual client bounds and scaled pixel dimensions |
| Interaction | Default/hover/pressed/focused/disabled; focus combined with hover/press; no global input injection |
| Text | Synthetic long labels and larger text; record clipping instead of claiming intrinsic measurement |
| Accessibility | Keyboard traversal/activation, visible focus, UIA/AT-SPI names/roles/states; human screen-reader use separately |
| Native defaults | Same native control type with/without LUI fallback overrides, in a qualification-only host; Gallery left column alone is not pristine toolkit evidence |

Use native window/content capture, not the inspector's logical map. Verify images
contain actual control pixels; blank/offscreen failed captures are failed evidence.
Use per-backend/OS baselines and mask only nondeterministic regions. Never compare
WinUI and GTK images for pixel equality. Document selected screenshot regions and
human review; screenshot similarity alone does not qualify behavior or accessibility.

For current and future candidates, use the *same* minimal project and Gallery on
the same worker/toolchain. Alternate run order; exclude one warm-up and collect
at least 15 process-start/first-visible-window samples, three 5-second idle samples,
and 200 alternating resize/style mutations. Record median/p95/p99/max where sample
count supports them, process working set/private bytes and native resource counts.
Keep headless launch, first native visibility, owner response, native submission and
physical paint distinct. `tests/sdk/BootComparison.py` is an existing paired startup
fixture; do not mix its headless wall-time metric with in-process probe timings.

## Initial campaign regression budgets

These are prospective engineering gates, not measured claims or SDK service levels.
Compare matched baseline/candidate fixtures on each qualified backend independently.
At least three paired runs must reproduce a breach before attribution; investigate
environmental noise rather than silently increasing the budget.

| Metric | Gate |
| --- | --- |
| Legacy layout/projection/interaction | Existing conformance stays unchanged |
| No-feature headless startup | Median increase no greater than max(10%, 2 ms); no new mandatory UI dependency |
| Gallery first native visibility | Median increase no greater than max(10%, 20 ms) |
| Gallery steady-state memory | Increase no greater than max(10%, 8 MiB), measured with identical controls/features |
| Owner resize/style mutation | p95 increase no greater than max(10%, 0.2 ms); existing workload ceilings also apply |
| Idle | No new polling, timers, pending work or repeat style projections attributable to theming |
| Repeated theme/profile changes | No control recreation, lost edit state or unbounded native-resource growth |
| Ordinary native hover/press | No new application Luau callbacks or per-frame property writes required |

Timing gates cannot close until native paired measurements exist. A future richer
profile may incur explicitly measured opt-in costs; those do not justify charging
unused applications. Keep [existing performance limits](PERFORMANCE.md) in force.

## Documentation reconciliation and remaining work

- README/SDK navigation now distinguishes the Preview.5 source contract from the
  retained Preview.2 download/tutorial. Do not invent a new public release URL or
  change historical website metadata and exact project pins.
- SPEC and roadmap no longer repeat the obsolete GTK-frame/nonproduction-Windows
  statements; they link to the implemented backend contract and qualification scope.
- Source library manifests still target `0.1.0-preview.3`. This is a real packaging
  constraint (`Package-Sdk.py` requires equality), not merely a stale label. Some
  library README preparation notes say Preview.2. They and the manifest are not a
  Preview.5 packaging contract. Updating catalogs, packagers and versioned website generators
  coherently is a separate release task; do not bump only manifest strings.
- This is the historical Stage 0/1 record. [Stage 2](PRESENTATION-STAGE2.md)
  records the implemented resolver, recovered GTK evidence and remaining native
  gates. The design oracle alone does not qualify runtime or platform behavior.
