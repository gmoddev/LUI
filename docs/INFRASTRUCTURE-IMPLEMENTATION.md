# Service and PostgreSQL implementation record

Development campaign, December 7, 2026 (America/New_York). Native worker paths use the December 8 UTC job date. This report distinguishes implementation, transport preflight, capability qualification, SDK admission, downstream integration and production readiness. [ADR 0096](decisions/0096-appearance-contract.md) and [presentation Stage 2/3 gates](PRESENTATION-STAGE3.md) remain in force.

The subsequent [foundation qualification continuation](INFRASTRUCTURE-FOUNDATION-QUALIFICATION.md) records the expanded faults/TLS, service-resource measurements, commit-uncertainty correction and isolated PSAP-CAD experiment. The [frozen V7 candidate qualification](INFRASTRUCTURE-CANDIDATE-QUALIFICATION.md) adds the native credential consumer, supervision and longer CAD evidence. The evidence and artifact pins below remain the original milestone record.

## Implemented scope

The isolated `infrastructure-service` checkout starts from `eb84ed8` (captured Stage 2/planning baseline), preserving the original dirty checkout and unrelated examples. The campaign integration owner coordinates shared State/network/ABI/tooling changes. Appearance/layout/backend source is unchanged by this infrastructure slice.

Implemented:

- Optional indefinite headless service mode using the existing owner pump, explicit readiness/stop/stopping notification, signal observation, finite drain and native retirement, with fixed structured diagnostics.
- Versioned trusted-owner count/byte/message budgets, advisory warnings, pending raw dial admission, retained-resource accounting, and active-versus-retained HTTP classification. HTTP v1/WebSocket v1 contracts remain compatible; HTTP v2 selects configured client capacity. The opt-in service profile has higher finite defaults.
- Optional libpq host adapter and public PostgreSQL package using owned ABI 2/schema 3. Parameterized statements, typed positional text/NULL/exact int8 results, lazy bounded executors, exclusive transaction leases, commit/rollback, queue/operation deadlines, cancellation, reset, statistics and deterministic retirement are implemented.
- Public Service/PostgreSQL sidecars and wrappers, project declaration generation through the existing merger (`LuiProjectTool --types`), focused conformance fixtures, transparent latency-attribution driver, and native SDK milestone staging with exact file/dependency/source inventories.

The maintained client candidate is libpq 18.7; Linux PGDG Ubuntu 24.04 artifacts are hash pinned in `native/postgresql/Dependencies.json`. The optional target requires the libpq 17 API or newer but a successful configure alone does not admit another client build. The first synthetic server tested was PostgreSQL 17.10, Docker image `sha256:742f40ea20b9ff2ff31db5458d127452988a2164df9e17441e191f3b72252193`. This is a development fixture, not a production server recommendation or the CAD server pin.

## Native conformance evidence

Native Linux tests ran in the existing clang 19/CMake 3.31 worker image, bounded to two CPUs and 6 GiB, using cached pinned Luau/Asio/Json sources. Only library dependencies were added inside the task container; no host toolchain or machine-wide configuration was installed or changed. The optional PostgreSQL fixture was task-owned, synthetic and loopback only. Its server is stopped between batches.

The initial shared regression run passed 15/16 suites. WebSocket conformance caught a changed legacy reservation value after delivery storage became configurable. The corrected formula preserves the legacy 16-message reservation and charges additional delivery metadata only above it. The failed log and corrected passing run are both retained. No performance claim is inferred from that fix.

Passing focused evidence includes:

- Service library strict checking and lifecycle, an idle service surviving until SIGTERM, lifetimes beyond one hour/uint64 saturation, forced drain deadline, malformed budget rejection and partial overrides.
- 100 simultaneous hosted HTTP connections, excess-connection refusal, and a real asynchronous admitted handler/response surviving drain.
- 100 simultaneous WebSocket sessions with native handlers and close-handshake drain, including retained closed handles.
- 100 TCP loopback connections (200 retained raw endpoint roots), rejection/accounting beyond the configured cap, and C/C++ ABI layout checks.
- Fifteen PostgreSQL capability cases on both Linux and Windows, with strict checking and generated declarations: profile/owned pool, exact parameter/value handling, schema fixture, exclusive rollback/commit, SQLSTATE and server-notice redaction, session reset, failed commit reporting rollback, queue overload, cancellation/retirement, queue deadlines while all connections are leased, finite operation deadline, statistics/close and reopening a retired pool generation.
- 64 concurrent HTTP client calls, with observed peak above the old 32-root ceiling. HTTP v1 continues rejecting a policy above its compatibility ceiling; HTTP v2 admits the configured higher capacity.
- Existing headless, native ownership/wake, HTTP, raw networking, layout, appearance resolver and appearance design-case suites. These shared checks are not native WinUI/GTK presentation qualification.

A test fixture initially used unsupported task.wait, then an HTTP/1.0 peer; those were fixture errors, corrected to an existing asynchronous HTTP API and HTTP/1.1 before claiming drain evidence. The original failure logs remain available. No new timer scheduler was added to conceal the limitation.

Windows built with the existing MSVC v143/Visual Studio 2022 toolchain and two compiler jobs in 145.039 seconds. All 15 focused CTest suites passed in 17.04 seconds, including the appearance resolver/design cases and retained headless/native/network regressions. Linux's final resource, WebSocket and 15-case PostgreSQL reruns passed after the cancellation/notice changes. The Windows PostgreSQL fixture first encountered a host-excluded port, then premature readiness against Docker's initialization server; the failed attempt remains retained. Selecting a task-only free loopback port and waiting for actual TCP readiness resolved the fixture failures without machine changes.

The exact optional Windows client archive is PostgreSQL 18.7-1, SHA-256 `ead0bbc27fb678fa24dcf86b738981323042abd073c744103bf7f3aed23f9a33`. Only private libraries, headers and notices were extracted; no installer or archived executable ran. The Linux client uses the two hash-pinned PGDG 18.7 packages. Both actual native providers reported zero resources at exit. This does not qualify TLS, unattended credentials or a shipping dependency set beyond the recorded development profile.

## Matched transport observations

The original `ServicePreflight.py` is unchanged. Original baseline source was built first from `eb84ed8`, then measured against the candidate in the same native Linux container/toolchain. Each 30-second run offered 3000 requests at 100/s with eight clients: 3000 admitted, zero failed and zero rejected in both.

| Observation | Baseline | Candidate |
| --- | ---: | ---: |
| End-to-end median | 0.4487 ms | 0.4637 ms |
| End-to-end p95 | 0.5184 ms | 0.5402 ms |
| End-to-end p99 | 0.5923 ms | 0.6246 ms |
| Client queue median | 0.0824 ms | 0.1016 ms |
| Maximum scheduler tick delay | 21.616 ms | 21.931 ms |
| Native HTTP policy benchmark p95 | 0.3087 ms | 0.3129 ms |
| Native HTTP policy benchmark p99 | 0.3265 ms | 0.4041 ms |
| Native owner-pump p95 | 0.0282 ms | 0.0285 ms |
| Native benchmark VM baseline/after | 289344 / 485664 bytes | 289344 / 485664 bytes |

Observed end-to-end p95/p99 increases are approximately 4.2%/5.4%; the small native benchmark's p99 also increased. One sequential pair cannot establish causality or close a regression gate. Client queue timing changed as well. No speculative owner-pump/style optimization was introduced to explain away these numbers. Linux measurements cannot replace the preserved Windows/QPC baseline, and neither is native presentation evidence.

Hashes: baseline host `84129307dba277fc0d09a7580a28194c70150f76c037a8c059d670dbb3b56103`, runtime `45f9f2b9abf45161d7d8dd1229ff8e982696395119b2dd7935254745b9a911e6`; candidate ordinary host `508fdbc8a66fa53254b8f7e119a5619979e97c5bf1cf2f342e63ab9b851fdda1`, runtime `fa0cc6e01a82ba72e1c48070c9b5a804a4f41a3cb0b6d203c3baa06746400f56`. Reports retain probe/fixture hashes, clock, failures, queues and exit/resource observations. Later source changes require the corresponding qualification rerun and artifact pin.

### Windows matched pair

The original Stage 2 runtime DLL was recovered unchanged (`8cc4fa51a4c3a8df77b13c005a6bc4b514f4a0e7b2a4d258b9faa2f76cf0f397`). The original headless executable was not recovered in its known artifact roots. Therefore this baseline uses the exact original headless source from `eb84ed8`, rebuilt against that frozen runtime with the same existing toolchain; it is not described as a recovered original executable. Both ordinary Service-flavor runs used the unchanged probe, QPC (100 ns reported resolution), 30 seconds, 100 requests/s and eight clients. Each completed 3000/3000 with zero failures/rejections.

| Observation | Reconstructed baseline | Candidate |
| --- | ---: | ---: |
| End-to-end median | 0.8393 ms | 0.8468 ms |
| End-to-end p95 | 15.8322 ms | 19.4414 ms |
| End-to-end p99 | 24.2544 ms | 24.9468 ms |
| Client queue median | 0.3463 ms | 0.3183 ms |
| Maximum scheduler tick delay | 33.9075 ms | 39.9509 ms |

The approximately **22.8% Windows p95 increase remains an open observation**. Candidate host SHA-256 is `b29553d7782a4e2b62a64fdc0700e2deb7ab52334e6b02cbca1e0a640e4c994b`; candidate runtime is `c9eec8647f3c2eb59b01b3cdffc1c93e4bfa858c8de8ccf9a4e65d70b68ed3c8`.

### Alternating attribution controls

Twenty-four serial runs then used three alternating baseline/candidate pairs per platform and poll interval (16 ms and 1 ms), with 500 requests over five seconds per run and no concurrent compiler, PostgreSQL or archival workload. All 12000 requests completed without failure/rejection. Values below are the three individual run p95 values, not pooled percentiles or confidence intervals.

| Platform / poll | Baseline p95 (ms) | Candidate p95 (ms) |
| --- | --- | --- |
| Linux / 16 ms | 0.5420, 0.5269, 0.5731 | 0.5260, 0.5051, 0.5255 |
| Linux / 1 ms | 0.5071, 0.5124, 0.4930 | 0.5713, 0.4913, 0.5181 |
| Windows / 16 ms | 16.2722, 18.0801, 16.3088 | 19.3195, 15.5188, 18.8115 |
| Windows / 1 ms | 17.7205, 15.7584, 18.0058 | 15.6508, 17.0455, 16.5419 |

The initial Linux increase is not consistent across these short controls. Windows tails occur in both versions and at both poll settings. TCP-connect p95 also spans roughly 15–20 ms on Windows, showing a connection/transport contribution; it does not isolate accept handling, OS scheduling or owner work. Individual p95 components must not be added or subtracted to invent a causal result. Short controls do not erase the original 30-second regression or establish sustained capacity. Default polling remains unchanged.

The measured attribution-driver revision also appended the poll flag to Linux's `uname` metadata subprocess before the timed workload. Those invocation lists and original reports are retained; platform metadata has that caveat. A subsequent driver-only correction confines the override to the named host, preserving its measured host invocation. No native binary changed, and the original driver hash remains attached to these observations. The correction is not presented as a remeasurement. The immutable preflight SHA-256 remains `3c0f25cc95c2fdd077f936b96a397e0acd6036e01d70005e23c999a5970f24d2`.

## SDK and downstream admission

Service and PostgreSQL native milestone bundles are independently staged through `scripts/Package-ServiceMilestone.py`, reusing existing SDK hashing and module catalogs. All four artifacts pin source `d4b75c3e0a25429244823b10ef68eb233ecef99b`, a 668-file exact source-input inventory, per-file hashes, dependencies and notices. Later evidence/attribution-driver edits do not silently retag these immutable artifacts. Their embedded implementation report is the staging-time record; this report and its evidence ledger supply the subsequent qualification outcome. Full desktop/.NET SDK/LuiToolchain entry gates remain independent.

| Artifact | Archive SHA-256 | Manifest SHA-256 |
| --- | --- | --- |
| SdkServiceLinux.tar.gz | `998c7065ea1df63d503d7c2482babff83243816d475ff7abc12080ad5a2e0606` | `82c91f03a3c7b630cc5657bd502d09463b021674c9d8cb1eddcb69b19542500f` |
| SdkPostgreSQLLinux.tar.gz | `37984c61ddc91cd3bece91462e9128029aba9460d027baa155cf0d5f039527a9` | `b5592d0fee0c918b449aa1ac0416fb520a177f30a34e1294effda921479f77cd` |
| SdkServiceWindows.tar.gz | `eb950f2a419161004f5e9d11dc0f7406c978165358fe9a7f6815515d9f92fa54` | `9661a4c9182a6cdc5ee4fe2455711930520a6370baaed58fa2bd724cfff73366` |
| SdkPostgreSQLWindows.tar.gz | `3994d36958aeff97033c3a0593aeb4e1a44778ab197b1c45be35e782857d2404` | `7f870b089a5277c6d8766d7c5c7e9aa71f3332f70ce87feca153e3a2a749cae6` |

Each archive was extracted to a new recipient directory and every manifest file hash verified. Both Linux bundles then ran in a fresh Ubuntu 24.04 container with no source/build/dependency mounts, no compiler/CMake/Python and unset LD_LIBRARY_PATH. Only runtime library dependencies were installed inside that disposable task container. `ldd` resolved the runtime and libpq from the bundle; the ordinary flavor has no libpq dependency. Public Service lifecycle, strict checking and generated declarations passed; the PostgreSQL flavor passed all 15 cases again. Linux runtime dependency versions are retained in the ledger.

Both Windows bundles passed the same checks after relocation with PATH restricted to Windows/System32 and the bundle's private DLLs. This is an isolated-folder check on the existing worker, **not a fresh Windows OS recipient**. That clean-OS/desktop gate remains open. The first external harness expected application prints without selecting development diagnostics; its successful process exit but failed harness assertion is retained separately, followed by the explicit-diagnostics passing run.

These exact native bundles support the **S1 bounded synthetic development profile**: Linux Ubuntu 24.04 x64 capability/clean-container evidence, and Windows x64 native capability/relocation evidence with the clean-OS limitation. Neither promotes S0, CAD M-02 integration, HA/security/operations or production readiness. A downstream owner must record its applicable entry review before consuming an LUI-dependent milestone.

PSAP-CAD remains read-only here; its local checkout advanced to `97e50dd7dd2da928a38877f13047c72c1e9940c9` during this work. No CAD domain, schema implementation or redundant application was added. Its owner must record the exact milestone source/artifact digest, applicable entry review, platform, compatibility evidence and remaining limitations. Pure R-01/direct SQL R-02 work and framework transport/provider evidence remain distinct. No CAD integration or production gate is promoted by this report.

## Remaining gates and Stage 3 recommendations

1. Close the fresh Windows recipient and matched latency regression gates. Longer alternating transport cohorts and timestamped accept/owner boundaries should investigate the Windows tail without changing polling or budgets speculatively. On final read-only recovery, Linux SSH still timed out; Windows has an active user console, private .NET 10.0.201 and no pinned 10.0.402. No foreground launch or installation was attempted. Native WinUI capture and existing GTK/presentation performance, AT, DPI/text-scale and memory gates remain independently open as recorded by presentation; no new native screenshots are claimed here.
2. Qualify PostgreSQL TLS identity/CA failures, authentication/secret provisioning and rotation, server restart, lost commit/cancellation ambiguity, large fields and sustained resource trends. Plaintext loopback tests cannot qualify these. libpq can allocate a large single field before our result limit; process RSS is not hard-bounded by payload credits.
3. Run the admitted PSAP-CAD transactional/sustained workload (including its repeated mixed-load and long soak/fault schedule) rather than creating another transactional application. Preserve rejection, unknown-outcome, memory/handle and owner-delivery evidence.
4. Generalize remaining native-domain/VM/protocol quotas only when required by measured downstream concurrency. Current native limits include four sessions, 32 requests/64 handles and 16 MiB per session, with 128 requests/256 handles and 64 MiB per domain. Resource count warnings do not bypass them. Add cancellable timers and supervised service-manager adapters through existing runtime ownership mechanisms when their separate contracts are admitted.

Existing presentation failures/blockers, historical measurements and original preflight artifacts are retained. No release or platform/production qualification follows from incomplete evidence.

## Evidence and worker closeout

The durable [qualification ledger](evidence/InfrastructureService-20261207.json) records artifact/test/report hashes, source pins, recipient results and individual attribution distributions. Raw reports, failed/corrected attempts, generated declarations and all four archives are retained locally under `build/infrastructure/FinalEvidence` and in the task-owned worker artifact directory `C:\Sandbox\Codex\Artifacts\LUIInfrastructure-20261208`. Earlier Linux shared-suite logs remain under `build/infrastructure/ServiceCandidate958` and the preserved worker container filesystem. Reproduction uses the committed Service/PostgreSQL fixtures and exact bundle manifests rather than a downstream application.

All native/recipient jobs drained; both synthetic databases and all three task containers are stopped. Worker-heavy generation 972 released normally at 04:47:50 UTC on December 8. Incremental builds/caches remain preserved under the campaign's worker workspace/build roots. The authorized cleanup removed only eleven verified inactive task Temp directories, recovering approximately 1.73 GB; the later much larger free-space change has unknown provenance and is not attributed to this campaign. No toolchain or machine-wide setting was installed or changed.
