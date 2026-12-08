# Infrastructure foundation qualification continuation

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

## PostgreSQL qualification

The actual maintained client remains private libpq 18.7. The new disposable server uses PostgreSQL 18.7, exact image identity `sha256:32f5fdbf4d27ebe0d4552313126a593400f40b21bff207e43617b2305838bce3`. Original PostgreSQL 17.10 evidence remains separate. All accounts, keys, certificates and data are synthetic, and all fixture listeners bind loopback.

Expanded cases cover exact signed int8 bounds/numeric/bool/timestamp/UUID/NULL/empty values; row and field limits followed by reuse; unavailable connection establishment; backend termination during query and transaction; commit loss before forwarding, during a server-observed deferred commit, after server acknowledgement but before client delivery, and after client proof of COMMIT before reset; canceled commit uncertainty; cancellation/completion races; pool exhaustion/recovery; and shutdown with outstanding work.

Fault proxies forward the PostgreSQL protocol unchanged. The during-commit case observes an active COMMIT waiting in the fixture's deferred trigger through an independent administrative connection. The after-reset case observes a client DISCARD following COMMIT. Stored rows and exact commit counts are independent oracles; no mutation is retried. A lost acknowledgement may leave a committed row even when the client reports Unknown.

TLS checks verify a valid chain/hostname with actual `pg_stat_ssl`, wrong hostname, untrusted CA, malformed CA input, expired server certificate, wrong password with a redaction canary, and rejection of ambient PostgreSQL credentials. Seven cases passed on both Windows and native Ubuntu. This does not qualify client certificates, credential rotation, unattended identities, arbitrary server versions or production deployment.

The old SDK's typed-minimum failure was a fixture SQL cast error (`-9223372036854775808::int8` casts the positive literal first). A separate control confirmed SQLSTATE 22003; typed text parameters correct the fixture without changing number semantics. All original failures, the wrapper-only overlay and exact-SDK successor results are retained separately.

## VM resource profiles

The V2 sustained runs recovered native queues and exited cleanly, but Lua heap usage continued growing. A minimal recursive-task reproduction observed environment depth 2 at task 1 and 101 at task 100. Each sandboxed child had wrapped its parent's proxy, retaining the prior chain. The successor correction gives each child a private fallback environment over the canonical owner globals; authored function/module environments and closures remain attached to their functions. Unsandboxed execution is unchanged. Implicit inheritance of another task's mutable thread-global shadows is no longer the fallback policy. A native regression alternates recursive defer/delay while checking depth and lexical captures. Successor native and sustained qualification is recorded separately from V2.

A 48-query burst failed with 10,000 VM interrupts at both 16 MiB and 64 MiB. The identical burst completed all 48 calls at 100,000 interrupts with either memory budget: four accepted operations and 44 admission refusals. This is measured owner-VM work before/during provider admission, rather than evidence that provider connection or pending-work ceilings should be removed.

The sustained workload therefore explicitly selects 64 MiB / 100,000 interrupts through the existing public manifest Sandbox contract. Framework defaults and native/provider budgets remain unchanged. The earlier default-profile failure is retained. Large CAD oracle/trace runs use a separately recorded, larger VM budget; they do not qualify responsiveness of an interactive workload at that setting.

## Protected credentials and persistence

The [bounded implementation and qualification plan](CREDENTIALS-AND-DURABILITY-PLAN.md) reconciles Storage atomic replacement, live/snapshot SQLite, crypto primitives, native ownership, DPAPI/Windows identities, Secret Service sessions and supervisor-supplied Linux credentials. Its first proposed consumer is an optional host-internal credential reference resolved natively for PostgreSQL, with prompts forbidden, bounded workers, explicit unavailable/locked/denied paths and generation-based rotation. No vault API, credential implementation, supervisor installation, encryption-at-rest claim or new storage architecture is admitted here.

Credential custody, encryption at rest, transactional durability and application authorization remain separate. Process interruption evidence cannot establish hardware power-loss behavior, replication, fencing or production operation.

## Evidence boundaries

Artifacts pin source `9000aa6e4f820bc76e6af0b195439e5ace8b2ae9` and 677 exact source inputs. Later qualification-driver changes are separately pinned; immutable SDK archives are not retagged. Both Windows flavors passed extraction/hash verification, strict checking, declaration generation, lifecycle and loaded-module inspection on the second existing Windows machine with a restricted PATH. No presentation or foreign non-system DLL was loaded. This is a fresh application directory, not a fresh Windows OS/VM.

Native incremental builds reused the existing MSVC/clang and dependency caches with two compiler jobs. Windows build took 12.799 s, followed by 15/15 focused suites in 17.223 s; Linux build took 7.424 s, followed by 15/15 in 8.328 s. Shared appearance/layout cases remain passing conformance evidence, not native WinUI/GTK presentation evidence. No toolchain or machine-wide setting was installed or modified.

Full sustained results, exact artifact pins, downstream disposition and worker closeout are recorded in the accompanying continuation ledger after the active batches drain. No release, S0/M-02 admission, platform qualification or production claim follows from an incomplete gate.
