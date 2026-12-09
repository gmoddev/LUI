# Physical Windows qualification reassessment

The subsequent [executed batch 1](PHYSICAL-WINDOWS-BATCH1.md) records normal worker recovery, both stronger HOSTPC recipients, current-user lifecycle, direct fiber transports, current V7 timing controls and the actual retained WinUI startup failure. Historical admission observations below remain the state of this reassessment, not the latest worker state.

December 8, 2026. This supersedes the fresh-OS prerequisite interpretation in [the earlier gate handoff](V7-ADMISSION-GATES.md). It does not change V7, erase historical failures, promote CAD gates or broaden the SDK's supported profile. [New observations and hashes](evidence/PhysicalWindowsQualification-20261208.json) supplement the frozen V7 ledger.

## Contract finding

ADR 0097, BUILD's optional service SDK contract and CAD's DownstreamQualification/LUI-02 require exact-byte clean-recipient/package evidence with reviewed source, artifact and platform profile. None explicitly mandates Windows Sandbox, a VM or a pristine OS. Treating Sandbox repair as a mandatory next step was an overly restrictive interpretation. Stop pursuing it as a prerequisite to ordinary native qualification.

An isolated recipient means a newly extracted, hash-verified package and separately created project running away from source/build/dependency trees, with controlled search paths, declared prerequisites and observed dependency loading. A pristine OS means independently established initial OS state without development installations. These are different claims. Neither physical PC is pristine. Installed global runtimes remain available even with PATH restricted; loaded-module inventory and prerequisite declarations are necessary, and selected probes cannot prove all future code paths have no ambient dependency.

The general SDK's public clean-machine, download/trust and full developer-journey claims remain separate from V7's optional native capability package. V7 has a MilestoneManifest and is not the full desktop SdkManifest/CLI package. Physical tests of V7 do not complete the entire DX campaign or automatically pass LUI-01/02.

## Verified machines and fiber

| Existing host | Observed configuration | Applicable role |
| --- | --- | --- |
| DESKTOP-B8V8NAN | Windows 11 Pro build 26300, Ryzen 7950X3D, RX 7900 XT, about 32 GiB, .NET SDKs 9.0.101/10.0.201 | Brief isolated recipient checks; network client; native interactive tests only in a coordinated safe window |
| HOSTPC / dockerbox | Windows 11 Pro build 26200, Ryzen 5900X, GTX 1650 SUPER, about 32 GiB, standard .NET SDK 9.0.317 | Admitted native/headless builds, service/performance server, second recipient and coordinated presentation endpoint |

Both have x64 VC runtime v14.51.36247.00 and several Windows App Runtime installations. Neither inventory lists the source-pinned .NET SDK 10.0.402. Local .NET runtime 10.0.5 exists; HOSTPC standard runtime inventory stops at .NET 9. These SDK/runtime facts are separate: a prebuilt self-contained WinUI package may execute without a compiler/SDK, while reproducing source with global.json rollForward=disable still requires its exact SDK. Inventory alone does not prove a particular WinUI artifact's framework/bootstrap prerequisites.

The active fiber interfaces are Ethernet 3 at 10.253.3.1 and Ethernet 4 at 10.253.3.2, both reporting 10 Gbps and zero observed adapter errors/discards. SSH succeeded with local bind 10.253.3.1, destination override 10.253.3.2 and the existing dockerbox host-key identity. Historical APIPA addresses in the skill were not reused. This is link/control connectivity evidence, not measured throughput or a LUI cross-host networking pass. No NIC, route or firewall setting changed.

## Executed recipient evidence

Both immutable Windows V7 flavors passed additional short local probes using the existing SdkRecipient.py: allowlisted parent environment, system-only PATH, empty working directory, private TEMP/extraction roots, archive/manifest hashes, strict checking, declaration generation, lifecycle and loaded-module inspection. The PostgreSQL probe uses the existing unavailable-loopback-connection/NotSent assertion; it does not qualify a live remote database. No compiler or native GUI was launched.

Observed application DLLs came from the SDK bundle; remaining DLLs came from Windows. No WinUI, GTK or CLR loaded. System-module paths/hashes and installed prerequisite inventory are retained. In particular MSVCP140/VCRUNTIME140/VCRUNTIME140_1 load from System32: the tested VC++ x64 runtime is a prerequisite, not evidence of stock Windows dependency absence. Python is the external test controller, not an observed SDK application dependency.

Retained V7 evidence already includes both flavors on HOSTPC in fresh extraction/project folders with restricted PATH, strict checking, declaration generation and native lifecycle, plus real provider/credential cases there. The new local allowlist/module-hash probe strengthens one endpoint. It is not falsely recorded as a new HOSTPC run: generation 1011 was Overdue under EngineIntegration1, so no remote workload or takeover started. Owner reconciliation was requested. Normal admission must precede its corresponding stronger probe or any benchmark. The older evidence remains valid for its original scope.

For the named prerequisite-bearing Windows profile, this is reviewable recipient evidence without virtualization. Keep pristine-OS/global dependency-absence claims unqualified. A reviewer still accepts the declared prerequisite profile and exact package; no gate is automatically promoted.

## Workload disposition

| Workload/gate | Can physical PCs satisfy it? | Remaining evidence/constraint |
| --- | --- | --- |
| Scoped V7 recipient, relocation, strict types, declarations and headless lifecycle | Yes; selected probes already pass on both physical hosts | Stronger HOSTPC allowlist/module-hash run awaits admission; dependency closure remains limited to exercised paths |
| Native WinUI appearance, editing, focus, Undo/IME, lifecycle, UIA and rendering | Yes; real GPU/display sessions are appropriate | Frozen matched presentation host/runtime, verified runtime/bootstrap prerequisites, approved idle/dedicated desktop and observer/AT journeys; source builds still need pinned SDK |
| Native CPU, frame/resource and latency measurements | Yes | Same-machine alternating baseline/candidate, controlled background load and observer cost; preserve budgets and physical paint versus publication distinction. Different PCs are not interchangeable benchmark baselines |
| Cross-host TCP/HTTP/WebSocket and recovery over fiber | Yes | Explicit bound addresses, admitted worker, existing permitted listener/firewall policy and no-prompt execution; paired client/server traces, error counters and client/server resource attribution. No firewall modification is authorized here |
| Windows native service readiness/cancel/drain/restart under current user | Yes; existing finite V7 native evidence applies | Repeat only for a concrete missing contract; this does not establish Windows SCM or another identity |
| Deployment account, DPAPI profile and SCM provisioning | Physical hosts are suitable in principle | Actual account/profile/supervisor must be selected and authorized. Installing a service, creating accounts or changing policy needs applicable permission; SSH-user success cannot substitute |
| Historical +3.6092 ms p95 attribution | Physical controls are suitable; two hosts do not reconstruct lost evidence | Original host executable/environment or additional discriminating causal evidence remains missing. Separate-fiber-client measurements are new controls, not replacements for historical loopback results |
| Full desktop DX/package journeys and M-01 entry | Can run physically when their artifact/profile is supplied | Full frozen SDK/CLI and bounded DX completion receipt/review still required; optional V7 capability evidence is insufficient alone |

Native presentation must verify which output/session is actually observed: both PCs also enumerate Parsec virtual display adapters. Hardware ownership and screenshots alone do not establish physical display timing, DPI or assistive-technology behavior. Do not launch over an active game/user session. No visible qualification window was opened in this reassessment.

## Precisely outside the present two-host evidence

1. **Pristine OS, missing-prerequisite and first-install absence claims:** existing development installations cannot establish absence of their global runtimes. An independently known minimal physical installation could do so; virtualization is merely another option. This is not an explicit prerequisite of the selected scoped recipient contract.
2. **Other OS/hardware configurations:** these two observed Windows 11 builds cannot qualify Windows 10 LTSC or untested driver/build profiles. A declared support matrix requires those actual environments, not necessarily VMs.
3. **Native Linux GTK/Wayland/X11:** two Windows desktops cannot substitute for the supported Linux native environment. The established Linux host is unreachable; offscreen or Windows tests do not close its GTK gate.
4. **Exact pinned source rebuild today:** 10.0.402 is absent from the enumerated existing profiles. Using 10.0.201 or 9.0.317 would change the build profile. Supply an approved existing exact toolchain/artifact or authorize provisioning separately; no install or architectural change is inferred.
5. **Unavailable historical binary/environment:** the fiber link cannot recover the original baseline state or prove a causal explanation for its historical percentile. Fresh physical controls can narrow hypotheses while retaining this limitation.
6. **Unapproved identity/boot/logout/SCM or power-loss scenarios:** these could use physical machines, but present authorization forbids required account/service/policy changes or reboot/disruption. Ordinary process kill is not hardware durability or startup evidence.
7. **Human AT, mixed-DPI/display-removal and physical feedback acceptance:** two PCs are useful endpoints, but a real supported display/AT setup, safe test window and human observation are still required. These are fixture/session prerequisites, not Sandbox prerequisites.

## Next bounded actions

Keep V7 source/artifacts and all 206 original reports immutable. Once the existing worker owner reconciles admission, use HOSTPC for the same allowlisted recipient/dependency probe. With approved noninterrupting native access and a frozen compatible presentation artifact, capture original baseline first and run the established WinUI appearance/input/resource/AT/display matrix on a physical output. Keep networking controls bound to fiber; verify listener permissions before launch rather than triggering firewall UI or changing policy. Continue matched p95 attribution only with a concrete hypothesis, independently of client separation controls. Choose and authorize the actual deployment identity before its provisioning/lifecycle cases.

No Sandbox repair, VM provisioning, reinstall, reboot, toolchain installation or machine-wide change is needed for this reassessment. Remaining practical blockers are admission ownership, artifact/toolchain/session readiness, missing Linux/historical evidence and deployment authority. Report those actual blockers instead of a blanket virtualization requirement. LUI-01/02 and M-01 remain unpromoted.
