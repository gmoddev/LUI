# Presentation qualification and content aware layout

Continue [Stage 2](PRESENTATION-STAGE2.md) and ADR 0096 while optional
[infrastructure development](INFRASTRUCTURE-CAMPAIGN.md) advances independently.
Do not reopen appearance policy or duplicate workbench, image, inspection or
window-metrics infrastructure. Native qualification remains open; shared layout
design/implementation can proceed without inventing platform support claims.

## Carry forward the native gates

| Gate | Current evidence | Next executable investigation |
| --- | --- | --- |
| Windows/native execution and source toolchain | [PRI-only corrected retained bundles](NATIVE-WINUI-RESOURCE-CLOSURE.md) pass mapping/event and Gallery/Settings capture checks; source-pinned 10.0.402 remains separate | Continue the declared prebuilt profile; exact source-rebuild qualification requires the pinned SDK without treating it as an execution prerequisite |
| Windows tails | [Twelve-pair repetition](NATIVE-PRESENTATION-REPEAT.md): median p95 difference +0.10285 ms, three breaches; identical-binary variation -0.2418 to +0.3108 ms. Opt-in counters narrow the remaining cost to script work outside backend callbacks | Continue phase attribution with existing public statistics and independent font/resize controls; retain every pair and the budget. Full collection at the common maximum does not explain p95 |
| GTK tails | Repeated budget breaches, later passing batches; original raw reports retained | Matched instrumented resolver/projection/Pump/frame boundaries, same harness on both binaries, burst and paced cohorts |
| Memory/resources | Node bytes 1424 to 1480; process/resource-growth matrix not measured | Identical features/control counts, warm steady state and repeated mode/profile/dock cycles, native/private allocation and handle/resource trend |
| Accessibility | Selected historical UIA/AT-SPI and current native focus evidence | Current controls, offscreen collections, navigation, names/patterns and human AT journeys under supported themes |
| Display/text scale | Stage 2 native GTK scale 1; other historical profile results separate | Scale 1/2, fractional/mixed DPI, OS text scaling, long translations, monitor removal/recovery and concurrent windows |

The worker recheck still timed out on Linux SSH. Windows SSH is available, but
its process listing cannot prove interactive desktop ownership or capture access.
Do not launch over an active user's session or install a toolchain without the
authorization noted in the infrastructure plan.

## GTK causal investigation

Re-analysis of the original four batches found 200 measured mutations totaling
roughly 60–84 ms per run and only 3–6 samples over 1 ms. The tight loop changes
font size and window geometry together, runs Luau compilation/owner work and a
native Pump, and has no independent frame-phase timestamps. Thus the existing
percentile describes that burst; it cannot locate a cause. Frame/event cadence
is a hypothesis, not an explanation established by these aggregates.

Preserve Legacy.luau and all original reports/binaries. Add opt-in harness phase
timestamps: script admission, style resolution/cache/serialization counts and
duration, backend property projection, native event/layout processing and frame
submission. Never sum a few phase p95 values into an invented total p95. Correlate
per-operation samples and compare whole-run distributions with warmup, run order,
binary/harness/fixture hashes and observer cost recorded.

Run the original unpaced burst unchanged, then independent matched paced cohorts
at declared cadences with sufficient wall time and sample count; neither replaces
the other. Separate font-only, resize-only and combined mutations. Use at least
three alternating pairs per cohort and retain failures. Keep the existing budget;
no sample filtering, outcome-selective reruns or attribution to GTK from mixed
owner/Pump numbers. Only measured dependent invalidation or redundant projection
should drive a resolver optimization. Native paint still needs separate evidence.

## Content aware layout vertical slice

1. Specify a shared measurement contract and bounded cache: content identity,
   font family/weight/size/role, wrap mode, available logical width, text/display
   scale, locale/direction and native font/theme revision. Distinguish unknown
   headless intrinsic metrics from real native measurements.
2. Extend the existing shared layout classification/optimization authority with
   constrained desired sizes and content/canvas sizing. Preserve explicit Size,
   Position, padding, min/max constraints, parent ownership and geometry facts.
   Backend text measurement supplies facts; it does not create native layout
   authority or a polling layout loop.
3. Implement TextLabel, TextButton and TextBox as one measured slice on WinUI/GTK.
   Test font/theme/text/width changes, wrap, empty/long/bidi/grapheme content,
   DPI/text scale, reparenting and bounded cache invalidation. Native editing,
   selection, Undo, focus and lifecycle remain retained.
4. Migrate Gallery and Settings to the public measured layout only after that
   contract passes; retain fixed-layout originals for regression. Expose real
   limitations instead of adding per-page text-width guesses or resize handlers.

No exact public property name is reserved by this plan. Settle it through the
existing API/geometry review before reflection/declaration generation. Tests must
compare against native text facts where available, not implementation-mirrored
constants or inspector screenshots.

## Professional desktop sequence

After the initial measurement slice, prioritize native icons/choice controls with
existing image resource lifetime and semantic colors; incremental keyed/range
updates in the existing virtual list before a table abstraction; keyboard row/
cell selection, sorting and accessible nonresident navigation; workspace restore
and multi-window/mixed-DPI/display-loss qualification using existing DockHost and
DesktopWindowMetrics. Existing SetItems retains visible identity/anchor but
rebuilds the complete index/height model; do not call it incremental complexity.

Run synthetic updates/network/native rendering concurrently with editable forms,
shortcuts and dock migration. Record owner, submission and physical feedback
separately. Validate clipping, selection, cancellation, renderer loss and resource
growth. CAD later supplies professional application-level workloads at admitted
pins, while these independent LUI regressions remain upstream.

Materials, advanced shadows, custom title bars, generalized drawing, TweenService,
rich text and advanced grid tracks remain deferred without a concrete requirement.
The completion criteria for the bounded DX campaign must be explicit; unrelated
future decoration or infrastructure features cannot silently expand that gate.
