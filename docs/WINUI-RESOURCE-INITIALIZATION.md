# Retained WinUI resource initialization investigation

The subsequent [native corrected-copy batch](NATIVE-WINUI-RESOURCE-CLOSURE.md) resolved this startup blocker and produced native mapping, Gallery/Settings and capture evidence. It retains an open presentation performance gate; the prepared-state observations below remain historical evidence.

December 8, 2026, America/New_York. This supplements the preserved [physical batch](PHYSICAL-WINDOWS-BATCH1.md). V7 and its successful recipient/network/service evidence are unchanged. No Windows repair, Sandbox, VM, installation, reboot or runtime architecture change was used.

## Attribution

The retained Stage 2 Baseline and Candidate fail while loading native control resources, after application bootstrap, backend creation and property/layout projection. Existing `--native-qualification` file logs recover `XamlParseException`: **Cannot find a Resource with the Name/Key TabViewScrollButtonBackground**. The exception code `0xc000027b` alone did not identify that cause.

Both bundles' WinUI DLLs and controls PRI match the pinned NuGet package. Both application PRIs have SHA-256 `febdd0b1fe6ac42ea6ec65680d7f31900cf4c8e0fffa3209394b77a94ccb43b9`. Generated startup requests `ms-appx:///App.xaml`, but the application PRI indexes the compiled application as `Files/WinUIApp.xbf`.

The construction harness supplied `dotnet build -o <directory>/WinUI` without a terminal directory separator. A focused direct WinUI reproduction with identical source and package versions establishes the following:

| Controlled comparison | Observation |
| --- | --- |
| Ordinary TextBox, Button, CheckBox, Slider | Load and exit successfully |
| Add ProgressBar, original output path | Same missing-resource error and `0xc000027b`, without loading LUI |
| Same binary, explicitly load the actual indexed application URI | ProgressBar loads; diagnostic only, no runtime workaround adopted |
| Build identical source with `-o <directory>/WinUI/` | Embedded entry becomes `App.xbf`; normal startup and ProgressBar pass |
| Copy only the corrected PRI into the original minimal bundle | Fail/pass/fail/pass when alternating original/corrected PRI; every other file remains identical |
| Fresh publish with isolated `--artifacts-path` | Correct `App.xbf` entry and passing ProgressBar |

The minimal projects use the same WindowsAppSDK.WinUI `1.8.260803003`, self-contained .NET 10.0.5 and available SDK 10.0.201. Original/fixed source and compiled App.xbf hashes match. This identifies a construction/resource-index defect for these retained inputs, rather than a requirement to redesign LUI or repair either Windows installation. It does not establish every Windows App SDK version's behavior.

The producer correction is to retain a terminal separator when specifying this construction output directory, or use the existing fresh isolated publish procedure. Do not rename App.xaml, add fallback brush keys, change installed runtimes or hardcode the diagnostic resource alias into application startup. The generated index must be checked, not merely the build exit code.

## Preserved diagnostics and limitations

Raw worker diagnostics are retained under `C:/Sandbox/Codex/Artifacts/LUIWinUIInit-20261208-*`. The verified local mirror is `build/infrastructure/WinUIInitialization/Diagnostics.zip`, SHA-256 `db1364920fe1aa9c39fccf768d70c60c3c9938c166df38e176fc20f356712aef`, with 123 indexed files. Local minimal source/build roots R7–R12 are under `C:/Users/aiden/.codex/tmp/LUIWinUIInit-20261208-*`; reports are under `build/infrastructure/WinUIInitialization/LocalR7`, `LocalR10`, `LocalR11`, `LocalR12` and `PriSwap`. The original failed probes remain retained.

The early minimal probes accessed or modified Application.Resources in the application constructor and caused their own early failure. Removing those observer operations allowed ordinary controls to load; those early failures are not evidence that the OS cannot initialize XAML. Link-only and physical-XAML-rename experiments also failed and are not proposed fixes. Merely copying the PRI to resources.pri did not fix the probe. A publish from reused malformed intermediates was inconclusive; the fresh isolated publish is the relevant control.

Guard-only checks reached the expected argument error on private and default logged-on desktops without constructing a window. All actual native windows ran on private desktops that were never switched onto the display. No global input or foreground activation was delivered to the user's desktop. Public resource-reference logging and existing application logs were used. Microsoft documents the [resource-reference diagnostic event](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.debugsettings?view=windows-app-sdk-1.8) and [PRI generation/indexers](https://learn.microsoft.com/en-us/windows/uwp/app-resources/makepri-exe-format-specific-indexers).

Automatic review blocked the earlier CDB coordination diagnostic for possible cybersecurity risk. It was not retried, rephrased or executed through another route. No debugger, dump or process-memory inspection was used. The permitted application/resource comparisons supplied the attribution above.

Generation 1015 was released normally at 01:13:54 UTC with empty native/compiler/debugger and owned-task censuses. The previous owner subsequently reported jobs overlapping the early diagnostic batch until 00:57:26 UTC; the initial reconciliation census had missed those jobs. Preserve that correction. No diagnostic elapsed time from that overlap is performance qualification. Subsequent native work requires fresh normal admission.

## Retained-bundle correction and admission boundary

A copied application PRI has been generated from the retained detailed dump using the installed MakePri. All **223** named resources preserve candidate types, values and qualifiers after the single `WinUIApp.xbf` → `App.xbf` rename. Corrected PRI SHA-256: `b0d7a3ad692dde5e823dd5b6a816d591ca649bdae0ea36ca04c51aae709cd922`. The original PRI and bundles remain unchanged. This is a separate native artifact correction, not V8 or a mutation of V7.

The prepared follow-through uses copied Baseline/Candidate bundles with only that PRI changed: native mapping/event round trip, three alternating matched Legacy pairs, Gallery and Settings. Original/final full inventories must agree; captures and failed/budget-breaching runs must be retained. Native execution, paint, editing state and performance evidence remain open until those workloads actually complete. A minimal reproduction pass alone does not complete presentation qualification. [The exact receipt](evidence/WinUIResourceInitialization-20261208.json) pins the evidence and pending state.

Work stops at the current external boundary: EngineIntegration1 holds generation 1016 with a current heartbeat, and a widened process census confirms its two Python controllers and GargantuanPlayer are executing. No LUI load started after the denied admission, no lease was reclaimed, and no slot is reserved. The prepared native follow-through requires that campaign's normal drain and fresh admission. Local reproduction is separately sealed in `LocalReproductionR2.zip` (78 indexed files), SHA-256 `a5a114d351b1aa1bd4a906a260f2600dd4442c07b54044f590f51b33d13028d5`.

The source-pinned SDK 10.0.402 remains a separate reproducible source-build requirement; it is not an execution prerequisite for these prebuilt self-contained bundles. No SDK was installed. GTK tail attribution, the bounded DX completion/disposition record, complete baseline SDK/CLI review and accountable M-01 admission remain independent gates. Real input/IME, human assistive technology, display/scale and physical feedback claims need their own applicable evidence; these private-desktop captures cannot supply them.

The owner chose current-user testing and left deployment qualification open. A deployment claim still requires a selected host/account/profile, service name/startup policy and credential provisioning/rotation source. The asynchronous connection controls remain valid scoped observations and do not attribute the historical Windows p95 regression. No CAD gate or release status changes here.
