# Native presentation repeatability and packaging follow-through

December 8, 2026, America/New_York. V7 and the original retained presentation
bundles remain unchanged. The [PRI correction](NATIVE-WINUI-RESOURCE-CLOSURE.md)
is incorporated into the supported Windows SDK/application packaging scripts.
**Native performance and bounded DX completion remain open.**
The subsequent [capability-scoped admission amendment](CAPABILITY-SCOPED-DOWNSTREAM.md)
permits independently reviewed headless CAD profiles without waiving these findings.
The [machine-readable receipt](evidence/NativePresentationRepeat-20261208.json)
pins the complete 383-file raw index and verified 13,563,147-byte evidence archive.

## Packaging producer

`Build-SdkWindows.ps1` and `Publish-Windows.ps1` retain a terminal directory
separator on managed output paths, then inspect the produced application PRI.
`Test-WinUIResources.ps1` requires `Files/App.xbf` and both self-contained WinUI
theme resources. It fails closed on missing, malformed or incorrectly indexed
resources and preserves package output for diagnosis. It uses the existing
source-build Windows SDK MakePri prerequisite; prebuilt SDK execution needs
neither MakePri nor a .NET SDK. No dependency version, XAML URI, global SDK pin,
runtime behavior or frozen archive changed.

The real-PRI regression fixture passes five cases: valid output is accepted;
misnamed application XAML, missing themes, malformed PRI and absent PRI are
rejected. An initial malformed-input diagnostic mismatch is retained with its
corrected rerun. PowerShell parsing and whitespace checks pass. Two isolated
diagnostic builds using existing SDK 10.0.201 also produce the correct resource
names with the terminal separator. They are not a substitute for the full
source-pinned 10.0.402 SDK publish/recipient qualification.

The first worker build's direct PowerShell `-File` validation was refused by its
existing execution policy. That partial build/log remains retained. Subsequent
artifact inspection invoked existing MakePri directly; no execution-policy
change was made. The pinned source-toolchain guard also fails as expected when
10.0.402 is absent. Neither failure was converted into a source-build pass.

## Unchanged-binary repetition

The predeclared `tests/presentation/NativeRepeatPlan.json` uses twelve balanced
baseline/candidate pairs and six identical-binary pairs, interleaved after every
second comparison block. All 36 native processes passed. Original Legacy fixture,
200 measured mutations plus one warm-up, OS, CLR, resource-corrected bundles and
runtime environment are unchanged. There was no concurrent build or worker load.

Each sample includes Luau font/resize work and owner Pump, not completed paint.
Percentiles use nearest rank per run. The allowance remains
`max(10% of baseline p95, 0.2 ms)`. No samples or failed pairs are removed.

| Paired observation | Result, ms |
| --- | ---: |
| Median candidate-minus-baseline p95 | +0.10285 |
| Range of p95 differences | +0.0184 to +0.5346 |
| Bootstrap 95% interval for median p95 difference | +0.0450 to +0.21755 |
| Budget breaches | **3 of 12** |
| Median candidate-minus-baseline median | +0.16205 |
| Bootstrap interval for median difference | +0.1239 to +0.1828 |
| Identical-binary p95 variation | -0.2418 to +0.3108 |

The original +0.4807 ms breach remains retained. Repetition demonstrates both
meaningful tail variation and a smaller persistent candidate cost. Neither the
typical passing p95 nor the identical-binary variance closes the gate. The
bootstrap resamples paired run differences (20,000 resamples, fixed seed 9608);
it does not pool thousands of mutations as independent experimental runs.

## Phase and collection observations

All original and repeated Legacy runs place their maximum at sample index 96
(zero-based; mutation iteration 97 after warm-up). A separate six-pair child-only
`DOTNET_TieredCompilation=0` control retains the spike in all twelve runs and one
budget breach. It rejects the proposed tiered-JIT explanation; it changes no
production settings and supplies no replacement acceptance result.

Two private managed source copies add opt-in timestamp/callback/CLR counters.
Their native runtime/frame/text DLLs remain byte-identical to the respective
frozen pair. Four balanced observer-off/on pairs (16 processes) all passed.
Counters use preallocated storage and serialize after measurement. Collection
and owner-thread allocation queries sit outside the timed mutation.

In all eight observed runs, the maximum coincides with one generation 0, 1 and 2
CLR collection. Typical mutations have the same 10,224 owner-thread allocated
bytes, two property callbacks, one 294-character style projection and thirty
arrange callbacks in both binaries. The spike is chiefly within the native
script call, outside measured managed callbacks. The remaining candidate median
cost also lies mainly there; Pump and callback medians explain little of it.
This localizes investigation but does not distinguish resolver work, native
serialization, compilation, marshalling or other interop overhead.

A single maximum among 200 samples **cannot by itself explain their p95**.
Collection coincidence is not a disposition of the budget breaches. No forced
collection, collector/JIT tuning, new runtime ABI or speculative resolver
optimization was introduced. Observer-off controls and all diagnostic outliers
remain available separately from the unmodified-binary acceptance cohort.

A subsequent predeclared 24-process diagnostic uses the existing public
PerformanceService statistics after each measured operation, with combined
observer-off/on, font-only and resize-only cohorts (three balanced pairs each).
All runs passed. Every measured operation reports exactly one additional layout
pass, so the latest-layout observation is unambiguous in this cohort.

| Controlled workload | Candidate-minus-baseline median, ms | Latest-layout median difference, ms |
| --- | --- | --- |
| Combined, observed | +0.17930 / +0.17360 / +0.20600 | +0.18490 / +0.17470 / +0.19900 |
| Font only, observed | +0.14005 / +0.14510 / +0.13045 | +0.13670 / +0.13715 / +0.12700 |
| Resize only, observed | -0.25390 / -0.21835 / -0.22175 | -0.24980 / -0.22445 / -0.22610 |

The persistent positive cost follows font-driven layout/style recomputation;
geometry-only work benefits from the candidate cache. Both font-only binaries
project the same one 294-character style and allocate a typical 1,656 managed
owner-thread bytes per mutation. Neither has a measured CLR collection in that
font-only cohort. Combined/resize controls still show shared collection spikes.
This separates the font/layout cost from native window resize and Pump. It does
not separate the resolver from native JSON serialization/interop tightly enough
to select a code correction. The extra public stats script perturbs execution
between samples; diagnostic p95 values do not replace the original acceptance
distribution. No behavior change was made to chase these sub-millisecond results.

### Present callback follow-through

An independent 24-run diagnostic on unchanged native DLLs additionally measures
the previously untimed managed Present callback, with three balanced pairs per
combined-off/on/font-only/resize-only cohort. Both diagnostic builds and every
native run passed. All observed mutations have one layout pass and thirty Present
callbacks. Font-only candidate-minus-baseline median differences are +0.12950,
+0.11900 and +0.12165 ms; Present callback differences are +0.00080, -0.00070 and
+0.00030 ms. The per-mutation script residual after Property, Arrange and Present
still increases by +0.12480, +0.12120 and +0.12410 ms. This missing managed phase
does not account for the persistent cost. Resize-only medians improve by
0.215–0.255 ms. Combined tails remain variable and include diagnostic breaches.

Do not sum phase p95s or replace acceptance with diagnostic passing pairs.
Runtime-side resolver, JSON serialization and geometry/PresentTree work remain
the next localized measurement boundary; no broad architecture change is justified.
The [supplemental receipt](evidence/NativePresentPhase-20261208.json) pins eighty
raw files and its separate archive. Original receipts/archives remain unchanged.
Generation 1028 released normally at 04:20:54 UTC with no owned process/task left.

## Additional native checks and capture review

Both retained corrected bundles pass the existing nine-group native window
lifecycle fixture, including prevented close, canonical redocking with editor
identity/selection/focus retained, error/retry, terminal windows, stale focus
fencing and replacement of the last window. Explicit cleanup ends with zero
views. These are native owner/lifecycle checks, not physical keyboard or IME tests.

Three appended public-API fixtures exercise lower Gallery, lower Settings, and
explicit-zero/invalid-set atomicity/reset. The original examples remain unchanged.
All three strict checks have zero diagnostics and all three native runs pass
32 appearance transitions without losing views, selected text or admitted focus.
The reset fixture verifies invalid mode/radius/theme assignments leave state
unchanged and removes local radius/border/color declarations through ResetStyle.

All fifteen PNG hashes/dimensions verify. Visual review finds lower typography,
explicit square corners, restored defaults and lower Settings form/actions in
the captures. Portable light/dark output is opaque. Native output retains alpha
and omits the window backdrop; it supplies no final composited contrast claim.
Derived contact sheets are review aids, not replacement captures. Fixed heights,
explicit scroll extents and the existing text-scale/clipping limitations remain
visible. No application-specific layout workaround was added.

Two additional native Gallery/Settings runs directly exercise TextBox edits:
set SelectedText, verify native CanUndo, switch appearance 32 times while
retaining the same edited control and Undo history, then Undo, Redo and restore
the original text. Both pass, with another ten hash-verified native captures.
Selected PortableDark captures were visually reviewed. This closes that scoped
programmatic native Undo/Redo check; it does not claim physical input or IME.

All runs used the existing current-user hidden Limited Interactive task/private
desktop mechanism, with no desktop switch, global input or machine-wide setting
change. Generation 1020 released normally at 02:44:04 UTC; generation 1021 at
02:54:48 UTC; generation 1023 at 03:08:11 UTC, each with empty owned native/compiler/task censuses. Exact inputs,
drivers, build logs, plans, reports, failed setup attempts and captures are under
`build/infrastructure/PresentationQualification/`.

Recalculate the reports from retained inputs with:

```text
python tests/presentation/AnalyzeNativeRepeat.py build/infrastructure/PresentationQualification/Repeat1
python tests/presentation/AnalyzeNativeRepeat.py build/infrastructure/PresentationQualification/TieredOff1
python tests/presentation/AnalyzeNativeTiming.py build/infrastructure/PresentationQualification/TimingRun1
python tests/presentation/AnalyzeNativeTiming.py build/infrastructure/PresentationQualification/TimingRun2
```

For fresh executions, retain the receipt's source/native/fixture identities and
plans. Use a new private source/output root; PrepareNativeTiming.py refuses an
existing receipt and requires exact source anchors. Exact executed build/worker/
task drivers are in TimingRun1/Drivers and TimingRun2/Drivers; original-binary
drivers/plans are in ExecutedDrivers. All heavy runs still require normal worker
admission and the unchanged private-desktop containment. Do not run those drivers
in their already-populated output roots or use diagnostic SDK/environment
overrides as an acceptance profile.

## Admission boundary

The historical headless +3.6092 ms finding remains separate. Successful recipient,
networking and sustained PostgreSQL cohorts were not repeated. V7's four archives,
206 original reports and 62 physical-host reports still reverify unchanged.

Windows p95 attribution/disposition and the existing GTK tail, native editing/
accessibility/display/resource and full SDK/CLI/profile completion receipts remain
open at their declared scopes. Real input/IME, human AT and the
complete DPI/high-contrast matrix are not inferred from these captures. The
source-pinned SDK build is distinct from prebuilt execution. No missing Sandbox
or pristine-OS requirement is reinstated. Deployment identity/provisioning stays
open by owner choice.

The [V7 M-01 packet](V7-ADMISSION-GATES.md) remains evidence for review, not an
admission. No CAD Planning, milestone, reviewer or profile field was changed;
LUI-01/LUI-02 and M-01 remain open/planned. Future layout/components do not become
additional entry requirements through this report.
