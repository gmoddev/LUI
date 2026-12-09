# Native WinUI resource correction: scoped qualification

December 8, 2026, America/New_York. The specific startup blocker is resolved for copied retained Stage 2 bundles. **Presentation qualification remains open.** This follows the preserved [resource-index attribution](WINUI-RESOURCE-INITIALIZATION.md); neither V7 nor the original presentation bundles changed.

## Executed correction and functionality

After Engine generation 1016 drained, LUI acquired generation 1017 normally at 01:37:57 UTC. A widened pre-run process census was empty. The existing logged-on HOSTPC account ran one temporary hidden Limited Interactive task. Each native process used a private desktop that was never switched onto the display, with no global input. No build, debugger, installation or OS configuration change was required.

Each original Baseline/Candidate bundle was copied, completely inventoried, then changed in exactly one file: `Lui.WinUI.pri`, SHA-256 `b0d7a3ad692dde5e823dd5b6a816d591ca649bdae0ea36ca04c51aae709cd922`. Executable, managed and native runtime, .NET and Windows App SDK files remain byte-identical to their respective originals. The original and corrected inventories reverified unchanged after execution.

All ten application runs exited successfully without timeout:

| Existing fixture | Evidence |
| --- | --- |
| NativeMapping, both bundles | Native bounds/DPI mapping, UIA name/help peer and programmatic text/slider event round trip passed |
| Legacy Gallery, three alternating pairs | Six captures and six 200-sample mutation runs; same immutable fixture SHA-256 `8ad950ecc8348cd859d29e9146346c72f480c9a2c35a6cf849699416dab1ecd7` |
| Current Gallery | 58 native views; initial, NativeLight/Dark and PortableLight/Dark captures; 32 appearance changes retained views, text, selection and admitted programmatic focus |
| Settings | 35 native views; the same five capture modes and 32 retained-state appearance changes |

Sixteen native XAML RenderTargetBitmap PNGs are retained. These are actual native control pixels, not inspector or recording-backend images. The existing fixture does not exercise native Undo/Redo, physical keyboard/pointer, real IME candidates, human assistive technology, reset-button invocation, all lower scrolled content or the complete DPI/high-contrast matrix. Those claims remain open; successful process exits do not supply them.

The task was removed after exact-action ownership checks. Final native/compiler/debugger and owned-task counts were zero. Generation 1017 released normally at **01:39:38 UTC**. No worker job or slot remains reserved.

## Performance: retain the breach

The existing metric times each Luau font/resize mutation plus native owner Pump, not completed paint or physical feedback. Each run retains 200 samples after its first warm-up mutation. Nearest-rank percentiles are reported; the [published budget](PRESENTATION-BASELINE.md) is an increase no greater than `max(10% of baseline p95, 0.2 ms)`.

| Pair/order | Baseline p95 ms | Candidate p95 ms | Increase ms | Allowed ms | Result |
| --- | ---: | ---: | ---: | ---: | --- |
| 1, B/C | 1.8139 | 2.2946 | 0.4807 | 0.2000 | **Exceeded** |
| 2, C/B | 2.1203 | 2.1288 | 0.0085 | 0.2120 | Within |
| 3, B/C | 2.1577 | 2.2097 | 0.0520 | 0.2158 | Within |

Candidate medians also increased: 1.3817→1.5986, 1.4295→1.5816 and 1.4268→1.61115 ms. Do not select only passing pairs or relax the budget. This batch establishes an open Windows presentation tail gate, not its cause. Use the existing presentation campaign's per-operation resolver/serialization/projection/native-event phase attribution before proposing an optimization. The historical headless Windows +3.6092 ms regression and asynchronous connection controls are separate evidence and remain unchanged.

The reports include end-of-run private bytes. They are not a retained-resource trend, steady-state growth matrix or first-visible-window measurement. `FirstCaptureAndChecksMs` includes the entire procedure and must not be relabeled startup latency.

## Capture review

Matched Legacy images have identical dimensions, 764×721. Unmasked comparisons found 26, 20 and 21 differing pixels, all in the ProgressBar edge strip at x20–531/y477–479. The same differences occur within baseline and within candidate runs; one baseline image is byte-identical to a candidate image. All pixels outside that strip match. Keep the original differences; this does not establish their temporal/animation cause or claim zero-pixel whole-image compatibility.

Portable light/dark Gallery and Settings captures are opaque and show native text, variants and selected inputs. Native-mode and Legacy captures contain transparency and omit the window backdrop/title bar. For example, NativeDark's root is RGBA (0,0,0,0), and a button background is (254,254,254,21). Viewing raw RGB as opaque creates misleading white blocks. No synthetic backdrop was added. Final composited contrast and physical presentation need the applicable window/display capture; these alpha-bearing root captures cannot independently establish them.

The explicit-height/scroll-extent limitations in Gallery and Settings remain visible. No page-specific resize workaround or new layout feature was introduced.

## Reproduction, preservation and remaining gates

Corrected bundles remain at `C:/Sandbox/Codex/Artifacts/LUIWinUIResourceClosure-20261208-Payload/{Baseline,Candidate}/WinUI`; remote raw output is `C:/Sandbox/Codex/Artifacts/LUIWinUIResourceClosure-20261208-Run1`. Local output is `build/infrastructure/WinUIInitialization/RetainedClosure1`. [The receipt](evidence/NativeWinUIResourceClosure-20261208.json) pins the 38-file raw index, reports, scripts and capture archive. Original failed initialization evidence remains intact.

V7's four archives, all 206 original qualification reports and all 62 physical-batch reports reverify unchanged. No successor SDK, runtime source change, dependency substitution or release was produced. Source-pinned SDK 10.0.402 remains distinct from execution of this prebuilt self-contained pair; none was installed.

This closes the specific native resource-initialization blocker and supplies scoped native functionality/captures. The bounded DX completion record still needs the performance disposition, remaining presentation evidence and full baseline SDK/CLI/profile review. Remaining matrix items qualify their named platform claims; unrelated future Stage 3 features are not added to the global M-01 entry gate. LUI-01/02 and M-01 remain open/planned; no owner/reviewer decision is inferred. Deployment identity/provisioning remains open by owner choice and is not added to M-01's capability requirements. Further qualification belongs to that existing presentation/DX workstream; no additional infrastructure functionality is proposed here.
