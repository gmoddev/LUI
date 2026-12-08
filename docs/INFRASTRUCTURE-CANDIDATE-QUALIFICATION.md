# Frozen infrastructure candidate qualification

December 8, 2026, America/New_York. This continues the [foundation record](INFRASTRUCTURE-FOUNDATION-QUALIFICATION.md); it does not replace its failures or retag its V3 artifacts. The implementation authority remains [ADR 0097](decisions/0097-service-host-resources-and-postgresql.md), existing native ownership contracts and the independent presentation gates. Artifact source is `5e1a6cc979cc9c6a62aa88f1d0f6383318263baf` (V7). No release or downstream admission is implied.

## Localized corrections

The actual CAD workload exposed two generic runtime defects. Both were corrected upstream, then the SDK was rebuilt and the CAD experiment repinned. CAD contains no private framework patch.

1. PostgreSQL result admission charged every string byte as a six-byte JSON escape. A bounded ASCII read was rejected despite fitting the configured encoded packet. Admission now counts actual JSON string encoding, including escapes and UTF-8, before field copying. Checked envelope accounting and the final serialized-packet enforcement remain. Independent serialization comparisons cover escape/non-ASCII boundaries. libpq can already hold an individual field before this check; this is not a bound on every allocation.
2. Explicitly closed Luau native handles retained their userdata-owned native reference until garbage collection. The large resident CAD fixture reached 64 closed transactions while Pending and Transactions were zero. Close now releases that reference once, preserves immutable identity and repeated-close behavior, and leaves in-flight/provider references under the existing retirement contract. The destructor releases only a still-owned reference. A regression retains 256 closed userdata values without forced GC: preserved old-runtime failure and corrected Windows/Linux success are retained. No native ABI, quota or CAD policy changed.

Large-result JSON decoding separately exhausted the ordinary execution-interrupt budget. The 256 KiB conformance case selects the measured 16 MiB/10,000,000-interrupt profile; defaults remain unchanged. The CAD full-snapshot oracle selects 256 MiB/100,000,000 interrupts. The sustained service selects 64 MiB/100,000,000 interrupts. These are different acceptance profiles, not permission to treat a snapshot oracle as a responsive service or to raise read-page limits.

## Protected credential consumer

The optional PostgreSQL host can resolve one explicit password source: existing `PasswordFile`, user-scope Windows DPAPI reference, or supervisor credential ID. Resolution stays native and occurs before admission. There is no Luau secret-return API, fallback, continuous polling or mutation retry. Missing, corrupt, ambiguous and unsupported sources fail closed with bounded diagnostics.

The native consumer bounds plaintext to 4,096 bytes and protected input to 64 KiB, rejects final symlinks/reparse points for protected references, forbids UI during DPAPI unprotection, and clears owned secret buffers. Capacity for the terminator is reserved before plaintext is read. The compatibility file path retains its established semantics. Arbitrary privileged readers, external provisioning copies and complete process-memory erasure are outside this guarantee.

Actual synthetic role-password rotation was tested: generation A succeeds, a fresh host using stale A fails without sending a mutation, atomically provisioned B succeeds in a new host generation, and the fixture is restored. Secrets are absent from Luau, argv and result diagnostics. Windows evidence uses the current SSH account and its DPAPI profile; Linux evidence uses the recorded root supervisor identity. Neither qualifies another service account, logout/boot behavior or a deployment identity. Linux `LoadCredential` was exercised; encrypted-at-rest `LoadCredentialEncrypted` and a provisioned host key were not.

## Existing service supervision

An installed systemd instance supervises a transient native service with `LoadCredential`, real HTTP/database health, bounded resource settings, restart-on-failure, a start limit and a stop deadline. Killing the main process produces one automatic restart and a new healthy PID. SIGTERM during an outstanding transaction cancels work, removes the transient credential directory/cgroup and exits with NativeResources=0. Existing signal exit status 130 is admitted through `SuccessExitStatus=130`; no new host lifecycle API or persistent service installation was needed.

This qualifies one transient root-identity configuration. The bounded test uses RuntimeMaxSec=120 while the host uses `--service --timeout-ms 0`. It does not prove indefinite life, boot-time provisioning, Windows SCM, crash-loop behavior across machines, durable power-loss recovery or production operations. An actual deployed service still needs its identity, supervisor policy, credential provisioning and operational review.

## Windows latency attribution

The original result remains 15.8322 to 19.4414 ms p95 (+3.6092 ms, +22.8%). The original runtime was recovered; the original host executable was not. Its exact-source reconstruction is identified separately. The unchanged preflight hash remains `3c0f25cc95c2fdd077f936b96a397e0acd6036e01d70005e23c999a5970f24d2`.

Independent native-client controls completed 27,000 requests across nine 30-second A/B/C runs. Asynchronous connection completion was sub-millisecond at p95; post-connect response processing was approximately 0.16 ms. Native client wakeup delay dominated its scheduled end-to-end metric, so that metric cannot replace the historical Python result.

Eighteen Python controls (54,000 requests) compared the default 5 ms interpreter switch interval with 0.5 ms. Reducing it did not remove the connect tail and often worsened it. The GIL explanation was rejected rather than adopted as an optimization premise.

The causal native control changed only connection completion: asynchronous Asio ConnectEx versus nonblocking WinSock connect/select. All 18 ten-second A/B/C runs passed (18,000 requests). Select connect p95 was approximately 16.20–16.26 ms, asynchronous connect p95 0.38–0.74 ms, and post-connect response p95 0.145–0.181 ms. This attributes the dominant measured fresh-connection tail to the Windows client connect/select completion path. It is not a kernel handshake trace and does not assign the historical absolute 3.6092 ms delta to an implementation commit. The historical performance gate remains open. No timer, polling or admission change was justified.

The exact V7 Service-only binaries completed nine serial 30-second unchanged-preflight controls, alternating A/B/C and C/B/A, with 27,000 requests and no failures/refusals. Baseline A p95 was 16.6042/17.8512/15.8209 ms; reconstructed baseline host with V7 runtime B was 16.4904/15.8015/16.9289 ms; V7 host/runtime C was 15.8020/16.0732/17.4599 ms. Both B-A and C-A change sign. These controls measure the actual successor but do not establish equivalence or erase the historical regression.

## CAD workload and measurement boundaries

CAD remains a separate repository and owns all policy, SQL, scenarios and expected outcomes. The experiment is an isolated test-only branch incorporating owner-qualified `cb6f7792a0d3b9a250ff5496c5b1cc834f5bf562`; tested source is `469f0c194bc95ff99761cd0bc462529d6e6871a1`. The extracted journey factory was compared against the original direct-SQL sequence: all 2,288 statements across four writers and 28 seed statements matched. Default replay behavior is unchanged. Full provider conformance includes the 79 existing reads and existing lifecycle, races, cancellation, uncertain-outcome and private-receipt cases. A final packaging correction moves the standalone test template into Python tooling to satisfy the unchanged source-admission guard; exact template equality to the tested source is recorded. The guard and all 71 CAD tooling tests pass.

The long cohort uses the existing create/response/unit/note/correction/location/contact/assignment/status/clear/close/reopen/receipt journeys. Four streams receive simultaneous fixed arrivals every 0.8 seconds, independent of completion (five operations/s aggregate), with missed scheduling and busy-stream refusal recorded. It includes five minutes warmup, thirty minutes measured load, transaction cancellation/recovery, a deliberately lost COMMIT acknowledgement, private-receipt reconciliation, quiescence and graceful shutdown. It is a public LUI SDK/database API workload with trusted synthetic context; it is not an authenticated public CAD endpoint or production provider.

The functional fault proxy originally added a roughly 395 ms p95 Nagle/delayed-ACK artifact. A direct control measured 23.1062 ms p95 and an explicit TCP_NODELAY proxy control 26.6302 ms. Only the opt-in fixture transport was corrected; runtime transport defaults were not optimized from this artifact. The proxy is synthetic plaintext; native TLS qualification is separate.

The service captures a bounded 4.46 MB synthetic input in 168 JSON chunks. That fixture remains resident and is part of the measured heap; it is not a product memory-footprint claim. Native queues, Lua heap, private memory, working set, CPU and handles are sampled. These measurements expose retention and GC variation, not cumulative allocation counts or an allocation rate. No forced GC is used. One finite cohort does not establish the CAD five-run/reference-hardware/12-hour targets or an unbounded lifetime proof.

The cohort completed in 2,108.814 seconds including setup/idle/stop, with 10,500/10,500 offered operations completed: 9,396 accepted mutations, 552 replays and 552 receipt reads. Failures, refusals and scheduler skips were zero. All 35 cancellation probes recovered (52.276 ms median, 53.311 ms p95). Exactly one lost acknowledgement produced Unknown and a positive private Committed receipt; 9,948 COMMIT attempts were observed, with no mutation retry. Final audit, outbox and receipt counts were each 9,396, matching accepted mutations exactly. Pending operations/transactions and runtime queues recovered to zero. Four idle pool connections remained until normal pool/host teardown; final exit reported NativeResources=0. Graceful stop took 0.920 seconds.

The 9,000 operations after warmup measured 15.823 ms median, 28.355 ms p95 and 46.295 ms p99 end-to-end (73.802 ms maximum). Queue p95 was 1.738 ms. Private memory changed from 48,103,424 to 48,197,632 bytes across measured samples; its last-ten-minute slope was +28.63 bytes/s. Lua heap peaked at 31,808,864 bytes and ended at 21,373,592 bytes; its last-ten-minute slope was -455.37 bytes/s across ordinary GC variation. Peak working set was 59,023,360 bytes. Measured subject CPU was 31.46 seconds, with 1.885% median of one core. Native handle peaks reached five during admitted transactions and returned to the one live pool handle between work; all were released at exit. These observations support bounded recovery for this cohort, not zero allocation, statistical stability or a long-term leak-free guarantee. No matched previous-runtime run of this exact large CAD fixture passed, so a framework memory/performance regression percentage cannot be inferred from the earlier smaller service fixture.

Full V7 CAD provider conformance also passed 94 cases, including all 79 existing reads. Windows/native Linux each passed 17 expanded foundation and six current TLS cases; protected credential suites passed 10/9 identity-specific cases. The real systemd restart/stop test passed, including old PID retirement and credential-directory/cgroup removal. Final measurements and 206 exact raw-report hashes are in [the V7 evidence ledger](evidence/InfrastructureCandidate-20261208.json).

## Recipients and Windows OS blocker

Both SDK flavors pass fresh-folder extraction, every manifest file hash, strict project checking, generated declarations and runtime lifecycle on Windows with a restricted PATH and in fresh Ubuntu 24.04 containers without compiler, CMake, Python or source/build mounts. The Service-only Linux dependency inspection has no libpq. A second existing Windows machine additionally checks actual loaded-module paths. Headless packages require no WinUI, GTK or managed presentation runtime. These checks do not establish a fresh Windows OS.

The owner authorized enabling Windows Sandbox and subsequently authorized component-store repair and a suppressed-restart retry. DISM RestoreHealth returned success, but feature enablement still failed with `0x80073712`; CBS identifies corrupt container/UtilityVm/Helium component metadata. Sandbox remains disabled; no restart occurred. Further matching repair media or another clean Windows VM/host is needed. No unapproved toolchain installation or other machine-wide change was made.

## Smallest downstream handoff

Use the immutable PostgreSQL Linux V7 archive for the next isolated CAD provider review; it contains the host, runtime, strict checker, declaration generator, public libraries, tests, licenses and pinned dependency manifest, with no GUI or build toolchain. Windows PostgreSQL and Service-only siblings are independently consumable capability artifacts. Full desktop SDK/LuiToolchain entry and LUI-01/02 remain separate. Do not substitute a moving source tree or swap this runtime into a retained Studio host without the pairing owner's qualification.

| Immutable artifact | Compressed bytes | Manifest SHA-256 |
| --- | ---: | --- |
| SdkPostgreSQLLinuxV7.tar.gz | 5,085,971 | `5c254e555de975b071ed5173871f1da9b5e2d29107bd1020d1e738f412c6353c` |
| SdkPostgreSQLWindowsV7.tar.gz | 32,489,406 | `0e890e8c9e2240b0169eadb925319d24c893c97fc212e6e04fc19a15b775f65c` |
| SdkServiceLinuxV7.tar.gz | 4,826,072 | `0753ae4cec1037a79d08433ee261777ebac80505751aa2ae312dfc93e3fc1905` |
| SdkServiceWindowsV7.tar.gz | 7,231,804 | `3977137a16365399e14bb3bf2d229d837a50d75d8686150cb1d91e5431a59a64` |

Archives are retained under `build/infrastructure/Admission/SDKV7`; archive hashes, all native hashes, 687 source inputs and dependency identities are in the companion ledger. Every archive's files are checked against its manifest. Core declarations have identical SHA-256 `b65b6a02bb32620372c212811a1421e2b43d3865f9b5c5192cf133ec2dfb3ff0` across the four artifacts; project-specific Service/PostgreSQL declarations are generated and checked separately. Owned ABI 2 and declaration schema 3 remain unchanged. The manifests remain Staged: this report supplies only the named scoped evidence and does not promote desktop or product entry gates.

| Capability | Disposition | Still required |
| --- | --- | --- |
| Shared/native conformance | 24 focused suites pass on Windows and Linux, including appearance/layout contracts | Native presentation evidence and maintained Studio pairing |
| PostgreSQL, TLS, credentials | Exact V7 synthetic native cases pass | Deployment identity, encrypted provisioning, other server/client versions and security review |
| systemd supervision | Real restart, health, stop and credential-directory cleanup pass | Admitted persistent deployment, Windows SCM and operational lifecycle |
| Sustained CAD | 35-minute cohort passes functional, recovery and accounting checks | Repeated/reference-hardware/12-hour work and product SLOs |
| Windows transport | Dominant connect/select tail localized | Historical absolute regression remains unattributed |
| Windows clean recipient | Existing-host/folder and second-machine evidence | Fresh OS/VM blocked by feature-store corruption |
| CAD milestone | Reviewable exact SDK candidate only | Explicit LUI-01/02 and M-02 admission; identity/egress/session gates unchanged |

Native WinUI/GTK capture, focus/editing/control identity, accessibility, DPI/text scale and presentation performance remain open. Recording backends and inspector captures do not substitute. No CAD ledger, security policy, presentation acceptance gate, ABI or release status was promoted.

Dockerbox generation 1010 released normally at 10:35:33 UTC with empty native/compiler census and all owned containers stopped. The native Ubuntu cohort drained normally; its PostgreSQL container is stopped and no owned native host remains. The local SSH controller lingered after every remote command completed successfully; its idle session was interrupted only after the remote process census was empty and the database stopped. Its resulting local exit 1 is a controller transport outcome, not a native runtime failure. SDKs, original/corrected failures, traces and incremental/vendor caches are retained. Later documentation commits do not retag the frozen V7 source/artifacts. The next action is review of this exact Linux provider candidate against the unchanged CAD entry/milestone gates, alongside fresh-Windows-host and deployment-identity qualification; no additional feature campaign is required by these results.
