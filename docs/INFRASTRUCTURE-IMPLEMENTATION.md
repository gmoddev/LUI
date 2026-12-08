# Service and PostgreSQL implementation record

Development campaign, December 7, 2026 (America/New_York). Native worker paths use the December 8 UTC job date. This report distinguishes implementation, transport preflight, capability qualification, SDK admission, downstream integration and production readiness. [ADR 0096](decisions/0096-appearance-contract.md) and [presentation Stage 2/3 gates](PRESENTATION-STAGE3.md) remain in force.

## Implemented scope

The isolated `infrastructure-service` checkout starts from `eb84ed8` (captured Stage 2/planning baseline), preserving the original dirty checkout and unrelated examples. The campaign integration owner coordinates shared State/network/ABI/tooling changes. Appearance/layout/backend source is unchanged by this infrastructure slice.

Implemented:

- Optional indefinite headless service mode using the existing owner pump, explicit readiness/stop/stopping notification, signal observation, finite drain and native retirement, with fixed structured diagnostics.
- Versioned trusted-owner count/byte/message budgets, advisory warnings, pending raw dial admission, retained-resource accounting, and active-versus-retained HTTP classification. HTTP v1/WebSocket v1 contracts remain compatible; HTTP v2 selects configured client capacity. The opt-in service profile has higher finite defaults.
- Optional libpq host adapter and public PostgreSQL package using owned ABI 2/schema 3. Parameterized statements, typed positional text/NULL/exact int8 results, lazy bounded executors, exclusive transaction leases, commit/rollback, queue/operation deadlines, cancellation, reset, statistics and deterministic retirement are implemented.
- Public Service/PostgreSQL sidecars and wrappers, project declaration generation through the existing merger (`LuiProjectTool --types`), focused conformance fixtures, transparent latency-attribution driver, and native SDK milestone staging with exact file/dependency/source inventories.

The maintained client candidate is libpq 18.7; Linux PGDG Ubuntu 24.04 artifacts are hash pinned in `native/postgresql/Dependencies.json`. The optional target requires the libpq 17 API or newer but a successful configure alone does not admit another client build. The first synthetic server tested was PostgreSQL 17.10, Docker image `sha256:742f40ea20b9ff2ff31db5458d127452988a2164df9e17441e191f3b72252193`. This is a development fixture, not a production server recommendation or the CAD server pin.

## Evidence collected so far

Native Linux tests ran in the existing clang 19/CMake 3.31 worker image, bounded to two CPUs and 6 GiB, using cached pinned Luau/Asio/Json sources. Only library dependencies were added inside the task container; no host toolchain or machine-wide configuration was installed or changed. The optional PostgreSQL fixture was task-owned, synthetic and loopback only. Its server is stopped between batches.

The initial shared regression run passed 15/16 suites. WebSocket conformance caught a changed legacy reservation value after delivery storage became configurable. The corrected formula preserves the legacy 16-message reservation and charges additional delivery metadata only above it. The failed log and corrected passing run are both retained. No performance claim is inferred from that fix.

Passing focused evidence includes:

- Service library strict checking and lifecycle, an idle service surviving until SIGTERM, lifetimes beyond one hour/uint64 saturation, forced drain deadline, malformed budget rejection and partial overrides.
- 100 simultaneous hosted HTTP connections, excess-connection refusal, and a real asynchronous admitted handler/response surviving drain.
- 100 simultaneous WebSocket sessions with native handlers and close-handshake drain, including retained closed handles.
- 100 TCP loopback connections (200 retained raw endpoint roots), rejection/accounting beyond the configured cap, and C/C++ ABI layout checks.
- Twelve PostgreSQL capability cases with strict checking and generated declarations: profile/owned pool, exact parameter/value handling, schema fixture, exclusive rollback/commit, SQLSTATE redaction, session reset, queue overload, cancellation/retirement, queue deadlines while all connections are leased, finite operation deadline, and statistics/close.
- Existing headless, native ownership/wake, HTTP, raw networking, layout, appearance resolver and appearance design-case suites. These shared checks are not native WinUI/GTK presentation qualification.

A test fixture initially used unsupported task.wait, then an HTTP/1.0 peer; those were fixture errors, corrected to an existing asynchronous HTTP API and HTTP/1.1 before claiming drain evidence. The original failure logs remain available. No new timer scheduler was added to conceal the limitation.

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

Observed end-to-end p95/p99 increases are approximately 4.2%/5.4%; the small native benchmark's p99 also increased. One sequential pair cannot establish causality or close a regression gate. Client queue timing changed as well. Repeated alternating attribution/poll controls and matched Windows measurements remain required before a stronger conclusion. No speculative owner-pump/style optimization was introduced to explain away these numbers. Linux measurements cannot replace the preserved Windows/QPC baseline, and neither is native presentation evidence.

Hashes: baseline host `84129307dba277fc0d09a7580a28194c70150f76c037a8c059d670dbb3b56103`, runtime `45f9f2b9abf45161d7d8dd1229ff8e982696395119b2dd7935254745b9a911e6`; candidate ordinary host `508fdbc8a66fa53254b8f7e119a5619979e97c5bf1cf2f342e63ab9b851fdda1`, runtime `fa0cc6e01a82ba72e1c48070c9b5a804a4f41a3cb0b6d203c3baa06746400f56`. Reports retain probe/fixture hashes, clock, failures, queues and exit/resource observations. Later source changes require the corresponding qualification rerun and artifact pin.

## SDK and downstream admission

Service and PostgreSQL native milestone bundles are independently staged through `scripts/Package-ServiceMilestone.py`, reusing existing SDK hashing and module catalogs. The manifest records immutable source revision, exact files, dependencies and platform/flavor. Full desktop/.NET SDK/LuiToolchain entry gates remain independent. Staging is not admission: the exact bundle must pass its clean-recipient checks and be named by the capability report before downstream consumption is authorized under that profile.

PSAP-CAD remains read-only here; its local checkout advanced to `97e50dd7dd2da928a38877f13047c72c1e9940c9` during this work. No CAD domain, schema implementation or redundant application was added. Its owner must record the exact milestone source/artifact digest, applicable entry review, platform, compatibility evidence and remaining limitations. Pure R-01/direct SQL R-02 work and framework transport/provider evidence remain distinct. No CAD integration or production gate is promoted by this report.

## Remaining gates and Stage 3 recommendations

1. Complete exact-byte native SDK staging and clean recipients, Windows native builds/tests and matched attribution controls. Pinned desktop .NET/WinUI capture and existing GTK/presentation performance, AT, DPI/text-scale and memory gates remain independently open as recorded by presentation.
2. Qualify PostgreSQL TLS identity/CA failures, authentication/secret provisioning and rotation, server restart, lost commit/cancellation ambiguity, large fields and sustained resource trends. Plaintext loopback tests cannot qualify these. libpq can allocate a large single field before our result limit; process RSS is not hard-bounded by payload credits.
3. Run the admitted PSAP-CAD transactional/sustained workload (including its repeated mixed-load and long soak/fault schedule) rather than creating another transactional application. Preserve rejection, unknown-outcome, memory/handle and owner-delivery evidence.
4. Generalize remaining native-domain/VM/protocol quotas only when required by measured downstream concurrency. Current native limits include four sessions, 32 requests/64 handles and 16 MiB per session, with 128 requests/256 handles and 64 MiB per domain. Resource count warnings do not bypass them. Add cancellable timers and supervised service-manager adapters through existing runtime ownership mechanisms when their separate contracts are admitted.

Existing presentation failures/blockers, historical measurements and original preflight artifacts are retained. No release or platform/production qualification follows from incomplete evidence.
