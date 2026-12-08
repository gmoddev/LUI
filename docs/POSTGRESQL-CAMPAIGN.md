# PostgreSQL and authoritative service execution

Prepared first infrastructure campaign, independent of completion of the
presentation roadmap. The optional provider and service lifecycle are now implemented; actual platform
qualification and remaining gates are recorded in [the implementation report](INFRASTRUCTURE-IMPLEMENTATION.md).
The proposed contract below is retained as planning history; the public
[PostgreSQL package](../libraries/PostgreSQL/README.md) and [ADR 0097](decisions/0097-service-host-resources-and-postgresql.md)
describe the implemented first milestone. Reuse
[owned native services](NATIVE-SERVICES.md), captured project loading, existing
headless networking and the [concurrent integration checkpoints](INFRASTRUCTURE-CAMPAIGN.md).

## Maintained provider and native boundary

Prefer libpq instead of implementing PostgreSQL's wire protocol. The official
documentation currently identifies PostgreSQL 19; choose an exact supported
security-patched client artifact at C1 and record its source commit/archive
digest, build options, license/notices, OpenSSL and other transitive components,
update owner and supported server matrix. A moving current URL is not a package
pin. [Maintenance policy](https://www.postgresql.org/support/versioning/) and
[PostgreSQL license](https://www.postgresql.org/about/licence/).

Use a separate optional provider target and Luau package, not a libpq dependency
of LuiRuntime or ordinary headless/GUI applications. First prove registration
through Lui_RegisterNativeServiceV2 with a configured trusted native Context.
The existing Start/Cancel/CloseHandle/retirement callbacks and managed kinds fit
pool and transaction ownership. Do not widen the ABI before this proof shows a
specific deficiency. Dynamic Query/Init does not carry arbitrary host profile
configuration: a pinned loader/configuration path is a separate package checkpoint.
The headless host currently admits only its compiled standard provider names
and exact hashes, so adding a DLL to disk is insufficient.

No raw pointer, PGconn or OS socket reaches Luau. One native executor owns each
connection; separate connections permit concurrency. This follows libpq's
[connection thread restriction](https://www.postgresql.org/docs/19/libpq-threading.html).
Use connection polling, parameterized extended queries, nonblocking flush/read,
and drain every result before reuse. DNS, authentication/key access and cancellation
also stay off the runtime owner. Initial implementation may use one bounded
executor per physical connection; test cost against a provider reactor before
introducing another scheduler. [Async processing](https://www.postgresql.org/docs/19/libpq-async.html).

## Proposed smallest Luau contract

The following names are proposals, absent from reflection/types until implemented:

| Wrapper operation | Owned native mapping and semantics |
| --- | --- |
| PostgreSQL.Open(ProfileId, Options, Complete) | OpenPool returns a Pool managed handle; ProfileId selects host-approved endpoint/database/TLS/secret configuration |
| Pool:Query(Sql, Parameters, Complete) | Query takes Pool kind; one parameterized statement, bounded positional rows/columns |
| Pool:Begin(Options, Complete) | Begin returns Transaction kind with one exclusive physical-connection lease |
| Transaction:Query(Sql, Parameters, Complete) | TransactionQuery takes Transaction kind; ordered calls, one outstanding call per transaction |
| Transaction:Commit(Complete), :Rollback(Complete) | Terminal attempt with explicit known/unknown outcome; release only after drain/rollback or connection retirement |
| Pool:GetStats(Complete) | Numeric occupancy, wait, result bytes and outcome counters; no SQL/parameters/credentials |
| Pool:Close(), Transaction:Close() | Idempotent local invalidation; transaction close schedules rollback, not proof it succeeded |

Every asynchronous operation returns existing NativeRequest. Separate native
Query and TransactionQuery methods avoid pretending one ABI method accepts two
provider handle kinds. Public Pool/Transaction wrappers retain opaque handles
and cannot forge or transfer them across providers/generations. Commit/failure
poisons the wrapper against reuse until the terminal state is known.

Proposed completion: `(Result?, DatabaseError?)`. A versioned binary result
envelope carries structured database failures under successful native transport;
the Luau wrapper converts fixed native admission/retirement errors separately.
This avoids changing the generic ABI's fixed error-string contract. Record Code,
optional five-character SqlState, operation phase, connection disposition and
Outcome. Do not expose server detail/hint, SQL, bindings, credentials or row
contents through default framework diagnostics. Error fidelity needs negative
disclosure tests, not merely SQLSTATE extraction.

Preserve NULL distinctly; Boolean, text, bytea and finite float values retain
their types. Signed int64 uses validated decimal digits outside the safe numeric
range, following SQLite's existing exact-integer convention. Numeric/decimal,
UUID and date/time values retain typed metadata and exact text until an explicit
conversion. Do not round identifiers or silently coerce timestamptz/local time.
OID/format/length metadata controls decoding, including empty bytes versus NULL.
Parameterized values never become SQL fragments. [Result and parameter APIs](https://www.postgresql.org/docs/19/libpq-exec.html).

## Transaction and failure semantics

Transactions own a physical lease across yields; callbacks from unrelated
requests cannot run on that connection. Cancellation/timeout/reload prevents
new calls, while the native executor drains, rolls back or destroys the physical
connection. A pooled connection returns only in a verified idle state with no
pending result or session-local contamination. Prepared statement/cache and
session settings are connection-local; use an explicit reset policy, not an
assumption that ROLLBACK clears everything.

SQL is trusted application input, never arbitrary SQL supplied by downstream
clients/plugins. Finalize transaction-control SQL admission at C1. Manual
COMMIT/ROLLBACK, session changes, multiple statements and procedures that alter
transaction state must not silently escape the managed lease. Verify server
transaction status before/after each step and retire an anomalous connection;
detecting an unexpected COMMIT does not undo it. Do not claim this detection is
a SQL sandbox or complete prevention. A maintained parser or stricter admitted
statement profile needs justification before implementation, not a new SQL parser.

| Observation | Contract |
| --- | --- |
| Rejected before native/database admission | NotStarted; no database operation issued |
| Confirmed server error/rollback before commit | Known failure/rollback for the stated transaction phase |
| Commit reply observed and validated | Committed under server/deployment durability settings; no automatic replication claim |
| Disconnect/cancel/deadline after possible commit, or lost completion | UnknownOutcome; never report rollback or retry a mutation automatically |

NativeRequest cancellation settles local delivery; it does not establish
database cancellation or rollback. libpq cancellation must use the maintained
nonblocking API on the chosen client and still drain results. A successful
cancel transmission alone proves no transaction outcome.
[Cancellation](https://www.postgresql.org/docs/19/libpq-cancel.html).
The application owns durable operation IDs/receipts and checks them after an
uncertain commit. CAD owns its receipt/audit/outbox schema and authorization;
LUI owns faithful outcome reporting and safe connection reuse.
Record actual fsync, full_page_writes, synchronous_commit, replication and storage
settings in the qualification manifest. A successful callback cannot strengthen
a deliberately weaker database configuration or establish remote durable copies.

## Initial bounds and protected configuration

Proposed admission envelope: one pool/profile in the first proof; default two,
maximum four physical connections; 16 queued jobs; 32 parameters; 32 columns;
256 rows; 64 KiB input packet, 16 KiB SQL text, 64 KiB field and 256 KiB result;
bounded connection/lease/query deadlines initially capped at 30 seconds as a
provider policy, within the existing ABI's 300-second maximum. Reject or return
WouldBlock before unbounded queueing.
These are design limits to validate, not implemented guarantees or downstream
capacity promises. Account for result reservations, connection leases and retiring
providers under the existing four-provider/16 MiB per-provider domain contract.

Use single-row/chunked retrieval before a complete result accumulates, with
SQL keyset pagination for large models. [Result chunks](https://www.postgresql.org/docs/19/libpq-single-row-mode.html).
Host quotas do not bound libpq's own allocations: one oversized field can still
allocate inside the client. C1 must measure this, inspect available allocation/
server query limits and decide whether an independently constrained native host
is necessary. Do not advertise a hard process-memory bound from output limits.
Pipeline mode, COPY, large-object streaming and notifications are later measured
extensions, not requirements for the first transactional slice.

Host configuration allowlists profiles, endpoints and trust material; no
ambient PG environment, passfile, service-file or arbitrary connection-string
override. TCP requires certificate and hostname verification with an explicitly
selected trust source. No downgrade after TLS/authentication failure.
[Connection and TLS controls](https://www.postgresql.org/docs/19/libpq-connect.html).
Synthetic bootstrap credentials belong to an isolated test instance only.
Protected profiles use the host credential resolver from
[service foundations](SERVICE-FOUNDATIONS.md), without exposing secrets to
unrelated plugins. Provider-scoped NativeHandles cannot simply be passed from a
credential provider to PostgreSQL; the broker belongs at the trusted host boundary.

## Executable work packages and exits

| Package | Implement or execute | Exit and blocker handling |
| --- | --- | --- |
| I0 contract and dependency admission | Exact libpq/transitives, SQL/type/error/cancel policy, configured-context embedding spike and memory limits | Reviewed contract/lock and focused feasibility evidence; unresolved hard bounds remain blockers |
| I1 optional native vertical slice | Parameter query, exact values, two independent connections, begin/query/commit/rollback, cancellation and shutdown | Independent unit/integration fixtures against disposable synthetic PostgreSQL; no GUI/CAD dependency |
| I2 service execution | Existing host service mode, readiness/drain and bounded capacity policy; integrate optional provider loading/configuration | Native host fixtures, 100 connected sessions only after admission-limit work; retain legacy CLI checks |
| I3 protected profiles and faults | Credential resolution, certificate negatives, uncertain commit, reset, process/DB interruption and leak accounting | Acknowledged receipt ledger matches actual durable state; unknown outcomes retained |
| I4 exact experimental SDK | Implemented sidecar/types, dependency hashes/notices, provider capability and independent Windows/Linux packages | Relocated clean recipient and pin compatibility; no feature in unselected packages |
| I5 provisional downstream consumption | Reviewed M-02 capability evidence after CAD DX/SDK entry | CAD owns application-level transactions/concurrency; general framework/security/operations remain separate |

CAD's separately authorized R-02 direct PostgreSQL tests can proceed before this
provider exists. Its current development-only ledger pins PostgreSQL 18.7 by image
digest and source revision. Use that as a server-compatibility test candidate,
not a libpq client dependency pin or LUI integration proof. R-01's standalone
Luau pin likewise needs explicit source/import/type compatibility at M-01.
The observed standalone Luau revision is 5d0e79e61d11ac01888802afabf2476d4e18a0f4;
LUI's cmake/Dependencies.json pins c0e346edd89066b44dca174c9f54ce84c746a540.
Their different pins prevent treating standalone success as LUI runtime/type
qualification even for framework-independent modules.

I0/I1 and service-host I2 development can run concurrently with presentation.
No provider/server package is installed or adopted by this planning change.
The immediate executable command is:

```powershell
python tests/headless/ServicePreflight.py --host <LuiHeadlessHost.exe> --runtime <LuiRuntime.dll> --seconds 30 --rate 100 --clients 8 --output build/infrastructure/ServicePreflight.json
```

## Qualification matrix

Test independent leases, serialization/isolation choices, read-your-write,
concurrent unique/foreign-key/serialization/deadlock errors and exact SQLSTATE;
int64 endpoints, decimals, Unicode, NULL/empty/blob and malformed type metadata;
parameter injection and single-statement rules; queued/running/commit cancellation;
slow DNS/TLS/auth and rejected trust/hostname; server restart/failover, expired
credentials and connection reset; transaction close/reload and stuck retirement;
row/field/result/queue exhaustion, native allocations and leak trends.

Inject disconnect before dispatch, during statements, after commit reaches the
server and before/after result delivery. Compare a synthetic unique receipt
ledger to state, not callback counts. Never retry an uncertain mutation blindly.
Run mixed networking/worker/database traffic while measuring owner responsiveness,
memory and queue tails. Preserve failed runs and exact host/client/server hashes.
Use Windows and Linux independently; server HA/fencing, backup restoration,
power-loss guarantees and operational readiness are separate qualification.
