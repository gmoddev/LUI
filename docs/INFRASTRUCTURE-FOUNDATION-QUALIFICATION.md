# Infrastructure foundation qualification continuation

This is the retained V3 record. The subsequent [frozen V7 candidate qualification](INFRASTRUCTURE-CANDIDATE-QUALIFICATION.md) records the credential consumer, supervision, further Windows attribution and current CAD experiment without changing these historical artifact pins or outcomes.

December 8, 2026 (America/New_York). Continuation from `fc3159f`, with the [first implementation record](INFRASTRUCTURE-IMPLEMENTATION.md), [ADR 0097](decisions/0097-service-host-resources-and-postgresql.md), existing native ownership contracts and downstream requirements as authority. Original evidence is retained. The presentation campaign's ADR 0096, native capture, accessibility, DPI/text-scale, latency and resource gates remain independent.

## Implementation and scope

The public PostgreSQL transaction wrapper now returns an explicit `{Ok=false, Outcome="Unknown", Code=Failure, SqlState=""}` result when native cancellation/deadline/delivery failure interrupts Commit. The existing Failure value remains present. This conservative result does not prove transmission, rollback or commit and never requests an automatic retry. The old SDK returned only `nil,"Canceled"`; the expanded fixture reproduced that behavior before the fix. The native adapter, owned ABI and generated method declarations are unchanged.

The headless host adds opt-in `--resource-sample-ms` diagnostics through existing network, WebSocket and native-domain statistics. Sampling is disabled by default. Numeric records expose retained/admitted roots, reservation and queue bytes, pending operations, sessions/handles/leases and refusals. No application callback, presentation dependency or new native ABI is introduced.

New external qualification drivers exercise TLS, commit fault barriers, exact results, bounded admission, cancellation, shutdown, OS resource sampling, matched transport controls and recipients. They are test tooling. PSAP-CAD's SQL, scenarios and policies stay in CAD; LUI does not import, fetch, build or launch CAD as a dependency.

## Windows latency investigation

The original 30-second observation remains **15.8322 to 19.4414 ms p95: +3.6092 ms / +22.8%**. The original runtime DLL was recovered; its original host executable was not. A baseline rebuilt from exact `eb84ed8` host source against the frozen Stage 2 runtime is explicitly a reconstructed executable.

Nine new serial 30-second controls alternated A/B/C, C/B/A, A/B/C using the unchanged preflight: 100 requests/s, eight clients, 27,000/27,000 requests, no failures/refusals. A is baseline host/runtime, B is baseline host/candidate runtime, C is candidate host/runtime.

| Pair | A p95 ms | B p95 ms | C p95 ms |
| --- | ---: | ---: | ---: |
| 1 | 17.0440 | 18.6044 | 15.8106 |
| 2 | 17.1715 | 18.5858 | 16.6058 |
| 3 | 15.5386 | 16.9052 | 16.7436 |

B-A is +1.5604, +1.4143 and +1.3666 ms; C-A is mixed. These results do not close the original gate. The preflight SHA-256 remains `3c0f25cc95c2fdd077f936b96a397e0acd6036e01d70005e23c999a5970f24d2`.

Fresh-connection attribution used three more 10-second pairs. A p95 was 15.3287/15.9705/16.3894 ms, B 16.2523/14.1891/15.7295 ms, C 15.3991/15.5063/18.3691 ms. DNS p95 was approximately 0.027–0.031 ms; socket-connect p95 approximately 13.614–17.820 ms. Persistent-connection echo p95 was A 0.7710/0.7487/0.7710 ms, B 0.7735/0.7678/0.7778 ms, C 0.7587/0.7648/0.7733 ms. All nine corrected persistent runs passed, using roughly 12–13 connections per 1,000 workload requests rather than 1,003 fresh connections.

The first persistent harness failed on an idle readiness connection at the server's timeout. Its replacement retires an idle cached connection before another request; it never retries a request. Both attempts remain recorded. Connect component distributions include startup/control calls: the roughly 510 ms persistent aggregate connect p95 is a readiness observation, not echo-request latency. Percentile components cannot be subtracted to establish causality.

The evidence narrows the large tail to workloads creating fresh connections; persistent processing is close across these versions. It does not distinguish the kernel/network path, accept backlog, worker scheduling and new retained-resource accounting. The ordinary measured host has no PostgreSQL adapter; service-only sampling and service-budget selection are inactive. No polling, cancellation or admission optimization is justified by this evidence alone. The Windows latency gate remains open, with timestamped accept/owner boundaries as the next focused investigation.

After the task-environment correction, six further serial 30-second A/B/C controls completed 18,000/18,000 requests without failure/refusal. Pair 1 p95 was A 15.8171, B 16.3553, C 15.5796 ms; pair 2 was A 16.4540, B 17.1737, C 18.6382 ms. B-A was +0.5382/+0.7197 ms; C-A was -0.2375/+2.1842 ms. These are separately pinned successor observations. They do not attribute or close the original +22.8% result. Python socket-connect timings also include client/runtime scheduling; they are not kernel traces.

## PostgreSQL qualification

The actual maintained client remains private libpq 18.7. The new disposable server uses PostgreSQL 18.7, exact image identity `sha256:32f5fdbf4d27ebe0d4552313126a593400f40b21bff207e43617b2305838bce3`. Original PostgreSQL 17.10 evidence remains separate. All accounts, keys, certificates and data are synthetic, and all fixture listeners bind loopback.

Expanded cases cover exact signed int8 bounds/numeric/bool/timestamp/UUID/NULL/empty values; row and field limits followed by reuse; unavailable connection establishment; backend termination during query and transaction; commit loss before forwarding, during a server-observed deferred commit, after server acknowledgement but before client delivery, and after client proof of COMMIT before reset; canceled commit uncertainty; cancellation/completion races; pool exhaustion/recovery; and shutdown with outstanding work.

Fault proxies forward the PostgreSQL protocol unchanged. The during-commit case observes an active COMMIT waiting in the fixture's deferred trigger through an independent administrative connection. The after-reset case observes a client DISCARD following COMMIT. Stored rows and exact commit counts are independent oracles; no mutation is retried. A lost acknowledgement may leave a committed row even when the client reports Unknown.

TLS checks verify a valid chain/hostname with actual `pg_stat_ssl`, wrong hostname, untrusted CA, malformed CA input, expired server certificate, wrong password with a redaction canary, and rejection of ambient PostgreSQL credentials. Seven cases passed on both Windows and native Ubuntu. This does not qualify client certificates, credential rotation, unattended identities, arbitrary server versions or production deployment.

The old SDK's typed-minimum failure was a fixture SQL cast error (`-9223372036854775808::int8` casts the positive literal first). A separate control confirmed SQLSTATE 22003; typed text parameters correct the fixture without changing number semantics. All original failures, the wrapper-only overlay and exact-SDK successor results are retained separately.

The final successor passed the original 15 cases with strict checking and generated declarations, 15 expanded cases, and seven TLS cases on each native platform. One earlier Windows cancellation fixture observed 24 public callbacks but provider Completed=23/Pending=1 in four of five diagnostic runs. Cancellation delivery precedes physical retirement; the corrected test observes bounded quiescence and then executes a fresh query. One recorded Windows retirement interval was 31.84 ms. The additional cancellation/deadline race accepts the already established server SQLSTATE 57014 outcome as well as native DeadlineExceeded/Canceled or successful completion. Its first Linux attempt incorrectly omitted that valid outcome; the failed report remains retained. No provider limit or cancellation guarantee was weakened to pass these tests.

## VM resource profiles

The V2 sustained runs recovered native queues and exited cleanly, but Lua heap usage continued growing. A minimal recursive-task reproduction observed environment depth 2 at task 1 and 101 at task 100. Each sandboxed child had wrapped its parent's proxy, retaining the prior chain. The successor correction gives each child a private fallback environment over the canonical owner globals; authored function/module environments and closures remain attached to their functions. Unsandboxed execution is unchanged. Implicit inheritance of another task's mutable thread-global shadows is no longer the fallback policy. A native regression alternates recursive defer/delay while checking depth and lexical captures. Successor native and sustained qualification is recorded separately from V2.

A 48-query burst failed with 10,000 VM interrupts at both 16 MiB and 64 MiB. The identical burst completed all 48 calls at 100,000 interrupts with either memory budget: four accepted operations and 44 admission refusals. This is measured owner-VM work before/during provider admission, rather than evidence that provider connection or pending-work ceilings should be removed.

The sustained workload therefore explicitly selects 64 MiB / 100,000 interrupts through the existing public manifest Sandbox contract. Framework defaults and native/provider budgets remain unchanged. The earlier default-profile failure is retained. Large CAD oracle/trace runs use a separately recorded, larger VM budget; they do not qualify responsiveness of an interactive workload at that setting.

## Sustained native service results

Both matched workload versions ran for approximately 540 seconds: 30 seconds idle, 480 seconds mixed load and 30 seconds recovery. Six HTTP clients wait 50 ms between requests and reconnect after five successes; 16 WebSocket clients wait 100 ms between echoes and reconnect after 100 messages. Those are closed-loop client ceilings, not a fixed offered rate. Four asynchronous PostgreSQL loops share a two-connection/four-pending pool. The schedule includes a 48-query admission burst, slow/incomplete HTTP clients, a slow WebSocket reader, malformed requests, a five-second database stop/restart, quiescence and graceful stop.

The before/after fixture contents are identical after universal-newline normalization. Their raw hashes differ only in line endings; the normalization receipt is retained. V2 used the explicitly pinned external fixture/driver; V3 ran its bundled fixture/driver. Windows measurements had no compiler, database fixture outside this workload, or historical archival overlap. Native Linux used one CPU affinity, nice 19, a 1.5 GiB address-space/120 CPU-second process envelope and a separate 0.5 CPU/512 MiB PostgreSQL container. These host profiles are not hardware-matched across platforms.

| Successor observation | Windows | Native Ubuntu |
| --- | ---: | ---: |
| Actual duration | 540.915 s | 540.557 s |
| Successful HTTP responses | 46,134 | 55,993 |
| HTTP median / p95 / p99 | 0.5245 / 1.2405 / 15.9127 ms | 0.8873 / 2.0499 / 3.2218 ms |
| Successful WebSocket echoes | 70,164 | 75,344 |
| WebSocket median / p95 / p99 | 0.2380 / 0.6281 / 0.9520 ms | 0.4276 / 1.2998 / 2.4300 ms |
| Graceful shutdown | 32.59 ms | 32.20 ms |
| Final Lua heap, before stop | 985,324 bytes | 1,089,172 bytes |
| Final private memory, before stop | 5,787,648 bytes | 9,289,728 bytes |
| Final working set, before stop | 17,047,552 bytes | 19,664,896 bytes |
| Median process CPU during load, one-core scale | 4.538% | 4.978% |

Both recovered zero pending pool operations/transactions, zero application WebSocket connections, zero runtime event/byte queues and zero sampled native/WebSocket pending queues. Both exited with NativeResources=0. Windows recorded 16 client HTTP resets, all within the deliberate admission burst; native Ubuntu recorded none. Refusals and malformed-client closure are retained rather than excluded from the report. Payload/reservation credits remain distinct from OS memory, libpq allocations and kernel buffers.

V2 ended with a 7,394,212-byte Windows Lua heap and 10,883,804-byte Linux heap. Its private memory ended at 15,556,608/19,755,008 bytes. Over seconds 350–500, private-memory slopes were approximately 19,912/17,933 bytes per second; the successor slopes were 1,053/41 bytes per second. The standalone 5,000-task reproduction changed from depth 5,001 and 1,614,744 bytes to depth 2 and 452,968 bytes, stable from task 100 onward. The new native regression also failed against the preserved old Windows runtime and passed on both successors. No forced GC or polling change was used.

Costs are measured, not assumed: total subject CPU during load changed from 25.375 to 23.875 s on Windows and 26.03 to 26.25 s on Linux. Linux's seconds-350–500 CPU median increased from 4.908% to 5.884% of one core, while the whole-load median was nearly unchanged. Its HTTP p95 increased from 1.9836 to 2.0499 ms and p99 from 2.8972 to 3.2218 ms. Windows HTTP p95 changed from 1.3209 to 1.2405 ms. These single paired runs establish the retained-environment correction and bounded recovery observations; they do not establish statistical equivalence, a workload SLO, an unbounded lifetime proof or a 12-hour CAD soak. The remaining small Windows allocator slope and cohort variability warrant longer downstream measurement.

## Provisional PSAP-CAD experiment

CAD owns the external driver and its domain/SQL/scenarios. Its isolated branch starts at `fefbea13d8963e32e8beecd4016f96b8990268fb`; final tested code is `b4b241cad9e7aee5fe0ae34375fdef682f1d43be`. The successor PostgreSQL Linux SDK passed 17 strict/runtime cases: all 69 existing lifecycle result/full-snapshot comparisons, two existing concurrent valid serializations, assignment rollback/cancellation, unavailable connection establishment, commit loss before/during/after acknowledgement, private-receipt reconciliation, and the existing own/other-actor/absent receipt goldens. The goldens' existing 66-step read fixture was administrative setup, not a large-read provider test.

The application receipt read initially returned SQLSTATE 42702 because its `request` parameter collided with the stored request column. CAD's one-line positional-argument correction preserves its existing center/actor filtering. This application defect is separate from LUI's canceled-Commit uncertainty correction and inherited task-environment retention. No domain or SQL mutation policy was duplicated; four expected commit attempts per fault scenario were observed without retries. During and after acknowledged commit loss, positive private Committed receipts reconciled the client's Unknown outcome. Before-forward loss retained Unknown without an assignment. The current CAD readiness ledgers still select RuntimeIndependentDevelopment with LUIIntegrationAllowed=false; this owner-authorized experiment admits no M-02, identity ingress, production adapter or operational deployment.

## Protected credentials and persistence

The [bounded implementation and qualification plan](CREDENTIALS-AND-DURABILITY-PLAN.md) reconciles Storage atomic replacement, live/snapshot SQLite, crypto primitives, native ownership, DPAPI/Windows identities, Secret Service sessions and supervisor-supplied Linux credentials. Its first proposed consumer is an optional host-internal credential reference resolved natively for PostgreSQL, with prompts forbidden, bounded workers, explicit unavailable/locked/denied paths and generation-based rotation. No vault API, credential implementation, supervisor installation, encryption-at-rest claim or new storage architecture is admitted here.

Credential custody, encryption at rest, transactional durability and application authorization remain separate. Process interruption evidence cannot establish hardware power-loss behavior, replication, fencing or production operation.

## Evidence boundaries

The intermediate V2 artifacts pin source `9000aa6e4f820bc76e6af0b195439e5ace8b2ae9` and 677 exact source inputs. Later qualification-driver changes are separately pinned; immutable SDK archives are not retagged. Both Windows flavors passed extraction/hash verification, strict checking, declaration generation, lifecycle and loaded-module inspection on the second existing Windows machine with a restricted PATH. No presentation or foreign non-system DLL was loaded. This is a fresh application directory, not a fresh Windows OS/VM.

Native incremental builds reused the existing MSVC/clang and dependency caches with two compiler jobs. Windows build took 12.799 s, followed by 15/15 focused suites in 17.223 s; Linux build took 7.424 s, followed by 15/15 in 8.328 s. Shared appearance/layout cases remain passing conformance evidence, not native WinUI/GTK presentation evidence. No toolchain or machine-wide setting was installed or modified.

The successor built in 68.681 s on Windows and 53.424 s on Linux, including additional affected test targets; 21/21 focused suites passed in 18.061/8.556 s. No unchanged vendor tree was rebuilt. This longer build than V2 reflects the shared runtime change and additional affected targets, not a service execution benchmark.

## Independently consumable SDK candidate

All successor artifacts below pin `1c2d470bde6e49b7abf5451cdcdd36caa0fd48bf` and 678 exact source inputs. Their manifests retain Staged status; the [continuation ledger](evidence/InfrastructureFoundation-20261208.json) supplies the qualified scope for these exact bytes. All four passed fresh extraction/hash checks, strict checking, declaration generation and lifecycle. The Linux recipient was a fresh Ubuntu 24.04 container without compiler, CMake, Python or source/build mounts, with runtime dependencies recorded. Both Windows flavors also passed on the second existing Windows machine with restricted PATH and actual loaded-module inspection. A fresh Windows OS/VM remains unavailable and unqualified.

| Archive | Archive SHA-256 | Manifest SHA-256 |
| --- | --- | --- |
| SdkServiceLinuxV3.tar.gz | `af39d7bcf43554e7ee5a4216395137eaf8d362403235229522e3020f376b9d16` | `fc1a26e6de826f9acbbfa3f48df7e728d054c668e38f1096de3e5c5dd33984cb` |
| SdkPostgreSQLLinuxV3.tar.gz | `eacc9936bcb167d83a54b857565ea79e7ac53a585742b4a8c204e6116e7b32cb` | `46de8095997c58fda4d7ae3e9658f45adde1f29d175c776a0f072969da72d23b` |
| SdkServiceWindowsV3.tar.gz | `555706f2fc9123a72b4b11c13fdc4a16f2ae8f30e633fed2db98d7b6dcafd1b0` | `e049d329a8ab19bbf1c7a2875b0a15124ea37f55fd0988a06579fb9d526079bd` |
| SdkPostgreSQLWindowsV3.tar.gz | `e60a9a31687bcefd046b4652ac2cc40ce06c2de7005545ff72efb4e149a693a7` | `f098016f43233d17f9ccb0a32f87133d44327f03a2b400e1bb258cff69120e71` |

| Capability | Current disposition | Remaining boundary |
| --- | --- | --- |
| Native Service/PostgreSQL SDK | Passed for named bounded synthetic development profiles | Full desktop SDK/LuiToolchain and deployment admission remain independent |
| TLS, typed results, faults, uncertainty, bounded cleanup | Passed on the two recorded native profiles | mTLS, credential rotation, unattended identities and other dependency versions are not qualified |
| Mixed sustained service/resources | Passed finite functional/recovery checks; retained-environment defect corrected | Longer cohorts, 12-hour CAD load, allocator trends and workload SLOs remain open |
| Windows transport performance | Open; explicitly excluded from performance admission | Attribute the original +3.6092 ms p95 observation with process/native boundaries |
| Fresh Windows recipient | Existing-host folder/second-machine checks passed | Clean OS/VM unavailable; no install attempted |
| Protected credentials/durability | Concrete bounded plan completed | Resolver implementation, exact service identities, rotation and storage failure/power-loss qualification |
| CAD product integration | 17-case owner-authorized experiment passed | LUI-01/02, admitted M-02, trusted identity ingress, long load, continuity and OPS remain open |
| Presentation Stage 2/3 | Shared resolver/layout cases retained and passing | Native WinUI/GTK capture, editing/focus identity, AT, DPI/text-scale and performance gates are not promoted |

## Closeout and next milestone

All owned native/compiler/database/recipient jobs are stopped. Dockerbox worker-heavy generation 986 released normally at 07:42:39 UTC on December 8; the requested seven-minute opportunity for the historical archival chat was honored, with no further LUI admission. Both native Linux fixture containers are stopped. Completed SSH control channels that lingered after verified successful remote exit were closed separately; their transport behavior is not reported as a native runtime hang. Reusable source/build/dependency caches, SDKs and failed/corrected evidence remain retained. No release, push, toolchain installation or machine-wide setting change was performed.

The next implementation milestone is the bounded optional native credential resolver experiment described in the credentials plan, plus process/native Windows latency attribution and longer admitted CAD service qualification. Preserve the existing storage/SQLite/native ownership contracts and presentation obligations. Do not generalize quotas, introduce another transactional application or redesign storage based on these measurements alone.
