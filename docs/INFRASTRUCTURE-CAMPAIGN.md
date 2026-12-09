# Concurrent infrastructure and presentation development

Owner amendment: [capability-scoped downstream admission](CAPABILITY-SCOPED-DOWNSTREAM.md)
replaces the older universal presentation/DX entry dependency below. Qualification
follows consumed capabilities and exact SDK/profile evidence. Native consumers
remain gated, V7 stays frozen, and operational/security requirements are preserved.

Assessment: December 7, 2026, America/New_York. Advance optional PostgreSQL and
service-host infrastructure alongside presentation qualification and Stage 3
layout. Completing every presentation milestone is not an infrastructure entry
condition. Preserve ADR 0096, existing runtime ownership and repository independence.

The first executable work package is [PostgreSQL and service execution](POSTGRESQL-CAMPAIGN.md).
[Service foundations](SERVICE-FOUNDATIONS.md) covers lifecycle, secrets, durable
storage, rendering, authentication and configuration. [Presentation Stage 3](PRESENTATION-STAGE3.md)
continues the existing campaign. These are implementation plans, not new supported
APIs or release announcements. The focused executable preflight added here is
`tests/headless/ServicePreflight.py` and remains immutable. The first implementation
now has [its own evidence/admission record](INFRASTRUCTURE-IMPLEMENTATION.md),
[service contract](SERVICE-RUNTIME.md) and [ADR 0097](decisions/0097-service-host-resources-and-postgresql.md).

## Assessment authority and admission

LUI assessment base: `9a6cabde501eb3c221f6cb97e2c6e0dcd583fb90` plus the current
uncommitted Stage 2 tree and its hash-recorded qualification artifacts. It is not
an immutable downstream SDK pin. Stage 2 implementation and open gates remain
as recorded in [its evidence](PRESENTATION-STAGE2.md).

PSAP-CAD was initially inspected read-only at
[`0251a5d86396b9bff9da8b13d125fb5e68dc16ba`](https://github.com/gmoddev/PSAP-CAD/tree/0251a5d86396b9bff9da8b13d125fb5e68dc16ba).
GitHub main and the clean local checkout agreed. During reconciliation both
advanced to owner amendment
[`5fdfb9d07fdcf55b94c29d17a5c8c1da310799fc`](https://github.com/gmoddev/PSAP-CAD/tree/5fdfb9d07fdcf55b94c29d17a5c8c1da310799fc).
Its [runtime-independent exception](https://github.com/gmoddev/PSAP-CAD/blob/5fdfb9d07fdcf55b94c29d17a5c8c1da310799fc/Docs/RuntimeIndependent.md)
and [ADR 0010](https://github.com/gmoddev/PSAP-CAD/blob/5fdfb9d07fdcf55b94c29d17a5c8c1da310799fc/Docs/ADRs/0010-RuntimeIndependent.md)
supersede the blanket pre-DX implementation ban for two narrow scopes. Principal
original requirements, unchanged except for that admission amendment, are
[LUIHandoff](https://github.com/gmoddev/PSAP-CAD/blob/0251a5d86396b9bff9da8b13d125fb5e68dc16ba/Docs/LUIHandoff.md),
[DownstreamQualification](https://github.com/gmoddev/PSAP-CAD/blob/5fdfb9d07fdcf55b94c29d17a5c8c1da310799fc/Docs/DownstreamQualification.md),
[Architecture](https://github.com/gmoddev/PSAP-CAD/blob/0251a5d86396b9bff9da8b13d125fb5e68dc16ba/Docs/Architecture.md),
[Continuity](https://github.com/gmoddev/PSAP-CAD/blob/0251a5d86396b9bff9da8b13d125fb5e68dc16ba/Docs/Continuity.md),
[Authentication](https://github.com/gmoddev/PSAP-CAD/blob/0251a5d86396b9bff9da8b13d125fb5e68dc16ba/Docs/Authentication.md),
[DeploymentProfiles](https://github.com/gmoddev/PSAP-CAD/blob/0251a5d86396b9bff9da8b13d125fb5e68dc16ba/Docs/DeploymentProfiles.md)
and [Benchmarks](https://github.com/gmoddev/PSAP-CAD/blob/0251a5d86396b9bff9da8b13d125fb5e68dc16ba/Docs/Benchmarks.md).
The handoff is a requirements assessment, not an admission ledger.

The current ledger records RuntimeIndependentDevelopment, R-01 active,
R-01/R-02 authorized and LUIIntegrationAllowed=false. Pure domain/protocol and
direct SQL work can proceed now using its standalone development toolchain.
Thirteen gates remain Open and eight LUI-dependent M milestones remain Planned.
Its LUI-01/02 integration entry gates require qualified DX and a reproducible
clean-recipient SDK; they cannot be provisional. Stage 2 completion alone does
not pass them. After integration entry,
individual capabilities may be admitted provisionally for bounded synthetic
integration; the entire infrastructure foundation need not be complete.
This LUI campaign does not edit or pass those downstream gates. Clarify the
bounded DX campaign completion criteria with its owner rather than silently
turning all future LUI presentation work into a perpetual downstream gate.

## Current capability and qualification inventory

Implemented means source and relevant focused tests exist. Qualification applies
only to the recorded binary, workload and platform; historical results are not
fresh evidence for this tree.

| Capability | Existing implementation and evidence | Genuine remaining gap |
| --- | --- | --- |
| Appearance | ui/style/Appearance.cpp; ADR 0096; Stage 2 native GTK pixels and shared tests | Windows pinned/native qualification; unexplained GTK tails; memory, AT and scaling |
| Layout | Shared list/grid/padding/constraints and geometry facts | Intrinsic measurement, content sizing and responsive distribution; no advanced grid project |
| Virtual collections | examples/conversation/Vendor/LuiUI/VirtualList.luau; tests/collections; 20,000-item model, 48 resident rows | Currently example-vendored, not a reflected CollectionView or a mature table. SetItems rebuilds indexes/heights; incremental range work and accessible nonresident navigation need proof |
| Commands and selection | LuiWorkbench/Commands, native focus/shortcuts, CheckBox, Slider, composed NumericInput | Native icons, choice controls and table selection/navigation; retain editor/IME ownership |
| Docking and workspace | LuiWorkbench DockModel/DockHost; ADR 0095; versioned Snapshot/Restore, retained contents/floats | Package pin reconciliation, mixed-DPI/display-removal/AT qualification; not a new docking implementation |
| Windows placement | DesktopWindowMetrics and WindowMetrics; signed physical bounds, logical client coordinates, monitor-work-area clamp | Live monitor removal, cross-DPI moves and sustained multi-window tests; GTK global placement remains unavailable |
| Native service ownership | ABI v2 buffers/handles, cancellation, wake delivery and retirement; Rust and runtime suites | Optional database/credential adapters and their packaging; provider-specific allocations are not covered merely by host byte quotas |
| Headless execution | tools/headless/Main.cpp; captured project, no UI, SIGINT/SIGTERM, native wake, fixed errors and cleanup | Default 30-second deadline, maximum one hour, two-second native retirement window; service readiness/drain/supervisor integration |
| Network services | Existing TLS, HTTP server/client, raw TCP/UDP and WebSocket; protocol and refusal suites | Raw TCP limit 64; hosted HTTP per-server and aggregate slots 32; WebSocket roots 8. A 100-connected-session claim requires bounded server-capacity work |
| Native PostgreSQL | No provider found in native/standard, libraries, host provider allowlist or reflection | Optional maintained libpq provider, managed transaction ownership, exact types, SQLSTATE and uncertain outcomes |
| SQLite | Snapshot and live native owned service; async transactions/cancel, exact int64, integrity check; hot-journal kill fixture | Live 128 MiB, exclusive lock, DELETE journal and restricted SQL; no encryption/key lifecycle or qualified continuity/power-loss profile |
| File persistence | Scoped StorageService and FileService; flush/replace, bounded streams and path/link defenses | Whole-file storage is not multi-record transactions; crash-left storage temp file fails closed; stronger recovery/acknowledgment profile |
| Credentials and crypto | Crypto random/hash/HMAC/HKDF/AES-GCM; explicit TLS certificates; secret text redaction | No reusable OS credential provider, protected secret reference flow, password KDF or verified identity package. Redaction is not key protection |
| Workers and subprocesses | Workers actors/pools; trusted FFI sessions; Process sessions/job/group retirement; FfiBroker | Actor/message limits; Process session lifetime max 30 seconds and two concurrent sessions; persistent provider supervision and OS confinement |
| Configuration | Config flat typed/default validation, Json/Binary/Encoding/Messages, Toml codec | Nested/versioned schema, secret references, atomic activation and generated form behavior; application policy remains downstream |
| Native rendering | FrameSurface CPU buffer admission; Presentation tickets; WinUI private GPU presenter/GTK textures | No public renderer-neutral GPU interoperability; native map embedding, multiple surfaces, thread/device loss and full copy-cost evidence |
| Browser/mobile | Separate limited experimental profiles | No inferred desktop networking/storage/multi-window parity; independent investigation only |

Native ownership limits currently include four live plus retiring providers,
64 MiB/domain, 16 MiB/provider, 8 MiB/value and 128/32 domain/provider requests.
Workers also consume provider capacity. Budget PostgreSQL, storage, workers and
credentials together; do not raise limits without measured admission/retirement
tests. Existing raw networking, HTTP and WebSocket ceilings are distinct and
cannot be combined into an implied 100-session capacity.

## Prioritized requirement matrix

| Priority and requirement | Reuse and bounded extension | Owner and dependent milestone | Acceptance evidence |
| --- | --- | --- | --- |
| P0 presentation closure | Preserve Stage 2, instrument GTK phases; qualify native desktop, scale and memory | Presentation; downstream LUI-01/03 | Matched native baseline, input/AT/DPI and resource matrix |
| P0 optional PostgreSQL | Owned ABI v2, Binary codec, provider loading and exact integer pattern | Infrastructure database; M-02 | Parameter/transaction/cancel/TLS/fault/receipt tests and clean recipient |
| P0 sustained service host | Extend existing headless scheduler/networking, opt-in lifecycle and capacity profile | Infrastructure host; M-02 | 100 connected synthetic sessions, overload, graceful drain, restart, 12-hour evidence |
| P1 credential foundation | OS-backed resolver, opaque profile references and explicit host grants | Infrastructure secrets; database hardening, M-06/07 | Wrong principal, locked/unavailable store, noninteractive failure, rotation and redaction |
| P1 durable local transactions | Qualify/extend live SQLite before selecting another engine | Infrastructure storage; M-06 | Acknowledged-ledger crash recovery, disk full/I/O errors/corruption; power loss separate |
| P1 adaptive layout and professional controls | Existing layout, images and workbench; incremental lists before tables | Presentation; M-03 | Long text, text scale, keyboard/selection/AT, concurrent update/render load |
| P1 rendering feasibility | FrameSurface and native sink lifetime; evaluate MapLibre Native/FFI | Independent rendering spike; M-04 | Copy/queue/thread/DPI/input, multiple surfaces, crash/device recovery |
| P1 authentication feasibility | Existing TLS/crypto and credential resolver; maintained OIDC/WebAuthn boundary | Independent identity spike; M-07 | Exact verifier, native ceremony, replay/issuer/audience, revocation and outage tests |
| P2 provider/configuration foundation | Process, Workers, FfiBroker, Config/Json/Toml | Infrastructure extensions; M-05 | Bounded IPC, health/backoff/drain, schema migration/activation and containment profile |
| P2 authority fencing substrate | Established database/deployment HA machinery; only reusable binding if needed | Deployment/CAD continuity; M-06 | Durable prefix, pause/partition, old-writer and egress fencing; no custom consensus |
| Deferred decoration | No new drawing, materials, TweenService, rich text, shadows or title bars | Later explicit requirement | Concrete downstream need before scope expansion |

## Independently executable work

```mermaid
flowchart TD
    Base[Reviewed integration baseline] --> P[Stage 2 native gates and Stage 3 layout]
    Base --> D[Optional libpq provider]
    Base --> H[Headless lifecycle and network capacity]
    Base --> C[Credential resolver]
    Base --> S[SQLite durability investigation]
    Base --> R[Rendering feasibility]
    Base --> A[Authentication feasibility]
    C --> DP[Protected database profile]
    D --> DP
    C --> SP[Protected local journal profile]
    S --> SP
    C --> AP[Qualified login and token lifecycle]
    R01[CAD R01 independent domain work] --> M1
    R02[CAD R02 direct SQL work] --> M2
    A --> AP
    H --> DB[Bounded database and service integration]
    D --> DB
    P --> DX[Qualified bounded DX and baseline SDK entry]
    DX --> M1[CAD M01 domain and commands]
    M1 --> M2[CAD M02 transactional core]
    DB --> M2
    M2 --> M3[CAD M03 workspace]
    P --> M3
    M3 --> M4[CAD M04 GIS]
    R --> M4
    M2 --> M6[CAD M06 continuity]
    SP --> M6
    M2 --> M7[CAD M07 identity]
    AP --> M7
```

Research and focused LUI tests can start now. The reviewed baseline is an
integration/code ownership checkpoint, not completion of all presentation gates.
Only LUI-dependent downstream integration admission waits for DX/SDK entry;
authorized CAD R-01/R-02 do not. Synthetic database
fixtures may initially use an isolated test credential; real protected profiles
wait for the credential boundary. Authentication research and storage fault
design need not wait for either PostgreSQL or adaptive layout.

## Worktree and integration boundaries

Proposed branches: presentation-stage3, infrastructure-postgresql,
infrastructure-service-host, infrastructure-secrets-storage. Create under
`C:\Users\aiden\.codex\worktrees\<name>\LUI` and attach each checkout to its
chat. No new worktree was created from the dirty baseline: first capture/review
only the authorized Stage 2 paths and preserve unrelated examples/together.
The infrastructure implementation checkout now starts at `eb84ed8` on
`infrastructure-service`, preserving the original dirty checkout. Each branch starts from an explicit integration commit and separate build,
dependency-cache configuration and evidence directory. Isolated worktrees do not
eliminate semantic conflicts in shared runtime contracts.

Until workstream owners are assigned at C0, this LUI campaign is the integration
coordinator for shared contracts/metadata/packaging. A branch owner must be named
before edits begin; logical workstream independence is not permission for two
owners to change the same ABI or generated inventory independently.

| Change area | Primary owner | Integration rule |
| --- | --- | --- |
| ui/layout, native measurement, appearance/backend projection | Presentation | Preserve existing geometry facts; no infrastructure appearance edits |
| Optional PostgreSQL sources/library/tests | Database | No mandatory dependency in LuiRuntime or non-database packages |
| tools/headless, service supervision and network capacities | Host | Coordinate endpoint/lifecycle contracts with database; preserve default CLI behavior |
| Credential resolver and SQLite/storage profile | Secrets/storage | Separate provider-local lifetime from cross-provider host trust; preserve existing SQLite profile |
| runtime/internal/State.h, owner pump, native ABI/domain | Named integration owner | Contract diff reviewed before either branch changes it; no independent ABI bumps |
| reflection/schema, sidecars, generated types/API | Named integration owner | Merge implemented metadata, regenerate once and validate declaration parity |
| CMake, dependency pins, CLI provider allowlist, SDK packaging/manifests | Named integration owner | Opt-in target/dependency graph and exact transitive artifact inventory; no isolated version-string bump |

Checkpoints: C0 reviewed baseline and ownership; C1 provider/host contract and
dependency admission; C2 independent focused tests on each branch; C3 combined
runtime/presentation/capacity regression run; C4 exact SDK and clean recipients;
C5 downstream milestone repin and workload review. Keep failed and inconclusive
runs. Rebase/retest against the integration commit; a branch's passing tests do
not qualify a different combined artifact. CodexLock coordinates shared-checkout
edits; the worker-heavy lease coordinates bounded native/Docker/test load.

## Incremental SDK and downstream milestones

| LUI checkpoint | Permitted consumption after review | Evidence still required |
| --- | --- | --- |
| Independent R-01/R-02, no LUI SDK dependency | Pure Luau domain/protocol and direct PostgreSQL schema/transaction development now | Their standalone toolchain and scoped evidence; no LUI provider/hosting or M milestone qualification |
| S0 bounded DX and baseline SDK | CAD M-01 pure domain/commands | LUI-01/02 Passed; exact commit, package digest, clean recipient |
| S1 database/service experimental artifact | Provisional M-02 on one declared host profile | Native provider/transport/transaction and compatibility evidence; no HA/security/operations claim |
| S2 adaptive desktop and workspace artifact | M-03 once sufficient presentation evidence exists | Native input, AT, text scale, docking/mixed-DPI and clean recipient |
| S3 optional renderer/provider/configuration artifacts | M-04/05 independently with their own dependencies | Renderer and provider-specific lifecycle/limits; simulated external systems |
| S4 protected journal and identity artifacts | M-06/07 independently | Durability/fencing or verifier/ceremony evidence for the exact profile |
| S5 integrated synthetic qualification | M-08 | CAD concurrent/transactional/recovery/12-hour workloads, distinct framework and security reviews |

These are evidence checkpoints, not proposed release version numbers. CAD remains
the primary application-level qualification workload. LUI retains focused unit,
integration, minimal reproduction and SDK tests without cloning, importing or
running CAD as a build/runtime dependency. There is no duplicate transactional
reference application, private downstream framework patch or new application
server architecture. Operational approval remains a separate downstream gate.

## Current evidence and decisions

The new preflight executed the existing headless host plus the hash-recorded
Stage 2 runtime on dockerbox: 3,000 binary-safe HTTP echoes over 30 seconds at
100 offered requests/second, eight client workers, zero failed or rejected
requests, scheduler progress and clean exit. The report is
`build/infrastructure/Evidence/ServicePreflight-30s-Final.json`. It is plaintext
loopback, not TLS/database/100-connected-session/12-hour evidence. Initial
manifest-port-range mistakes and the earlier coarse-clock run are retained;
the final probe uses a recorded high-resolution performance clock.

Presentation evidence was re-examined: the 200-sample GTK bursts cover only
roughly 60–84 ms of measured work, with 3–6 samples over 1 ms per run. Existing
combined timings cannot attribute spikes to resolver, projection or native event
processing. A fresh passing batch cannot close that causal gap. The worker still
has only .NET 10.0.201 in the selected SDK location; Linux SSH still times out.
An SSH process listing is not proof that a dedicated interactive desktop is free.

Decisions requiring review before adoption: exact libpq artifact/transitives and
maintenance owner; public transaction/error/cancellation contract at C1; service
capacity and lifecycle budgets; credential mechanism/service identity and
recovery policy; any renderer GPU extension. No live credentials, external
provider registration, real data, HA provisioning or release publication is
authorized by this plan. Installing the missing worker toolchain needs explicit
authorization under the [remote-build-worker skill](C:/Users/aiden/.codex/skills/remote-build-worker/SKILL.md):
“Do not install toolchains, alter machine-wide settings, or delete caches unless
the user explicitly authorizes that change.”
