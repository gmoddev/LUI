# Service foundations and feasibility investigations

Companion to the [concurrent roadmap](INFRASTRUCTURE-CAMPAIGN.md) and
[PostgreSQL work package](POSTGRESQL-CAMPAIGN.md). Preserve the current runtime,
native ownership, networking, storage and workbench implementations. New profiles
and APIs below are proposed until their implementation and exact qualification
evidence exist. Research/spikes can advance independently; dependency adoption
and production readiness require their own review.

## Headless lifecycle and capacity

This section records the pre-implementation baseline and proposed expansion.
The implemented first slice is documented in [Service runtime](SERVICE-RUNTIME.md)
and its [evidence/admission report](INFRASTRUCTURE-IMPLEMENTATION.md). Keep the
original preflight and broader operational gates below as separate authorities.

The current host already captures immutable projects, refuses presentation,
applies explicit grants, wakes for native completion, pumps networking and
retires native sessions. SIGINT/SIGTERM set an interrupt flag; shutdown destroys
the runtime and pumps native retirement for up to two seconds. Context environment
values are allowlisted, subprocesses are operator-selected, and failures use
fixed nonmodal diagnostics. Reuse tests/headless/Qualification.py, WebSocket.py,
Workers.py, Processes.py, ProcessSessions.py and LiveSQLite.py.

Concrete limitations from source:

| Area | Current bound/behavior | Required service work |
| --- | --- | --- |
| Lifetime | Default 30 s, maximum --timeout-ms 3600000; exit when pending work drains | Opt-in supervised service profile with explicit keepalive and stop; preserve bounded CLI defaults |
| Network occupancy | Raw TCP 64; hosted HTTP aggregate/per-server 32; accepted/outbound WebSocket roots 8 | Budgeted service capacity profile; prove 100 connected sessions and overload before claiming the downstream envelope |
| Shutdown | Interrupt then teardown, two-second native retirement | Stop admission, mark unready, drain/resolve outstanding work with finite deadlines, then retire; stuck providers remain pinned until process termination |
| Readiness | No general application/service readiness contract | Explicit application-ready state after dependencies; separate liveness and degraded readiness, no mandatory public health port |
| TLS configuration | Trusted in-memory Lui_SetTlsOptions, private TLS provider; no ordinary manifest key loading | Host-selected certificate/secret configuration, renewal/revocation/reload failures and clean-recipient service identity proof |
| Observability | PerformanceService, HTTP/WebSocket/native counters and bounded diagnostics | Low-cardinality phases, connection/queue occupancy, cancellation/unknown outcomes, restart reason and sustained memory/handle trends |
| Process providers | Two sessions, max 30 s invocation lifetime, bounded IPC | Optional persistent-provider lifecycle profile with separate startup/request/idle/drain deadlines; no weakening of ordinary tool execution |

Implement service lifecycle in tools/headless and its existing owner wake/pump.
Use a small Starting/Ready/Degraded/Draining/Stopped state machine. On stop, close
new admission, settle authorized outstanding work or report uncertainty, stop
workers, then retire. Signal/SCM handlers only set state/wake; they never execute
Luau or wait for database I/O. A shutdown deadline does not authorize force-unload
of provider code. OS supervision owns final process termination and restart.
Investigate systemd and Windows SCM integration as deployment adapters, with
service account, stop/restart, exit status, readiness and bounded backoff evidence.
Do not invent another application server or mandatory container topology.

The executable ServicePreflight.py checks open-loop offered load, bounded queue
admission, binary HTTP echo, timer progress and normal close using public APIs.
Its 30-second/eight-worker run is not a 100-connected-session soak or a latency
service level. Windows measurements use QueryPerformanceCounter through Python
perf_counter; the report records clock resolution and exact host/runtime/probe
hashes. Failed requests remain in latency distributions; rejected arrivals are
counted separately. It creates no transactional reference application.

Qualification progression: existing focused tests and this probe; 100 connected
sessions after capacity work; repeated 30-minute mixed network/database/worker
runs; a 12-hour synthetic soak with fault schedule. Measure memory/handles,
queues, owner wake/delivery latency and p50/p95/p99/max including overload,
disconnect, cancellation, slow readers, certificate failure, restart and drain.
Use open-loop arrivals and preserve rejection/unknown-outcome counts. Windows
and Linux are independent profiles. CAD supplies its representative transactional
journeys and operator shifts after admission; generic probes remain runnable
without CAD. No long-running service qualification is claimed here.

The downstream benchmark's unmeasured reference envelope is 100 authenticated
sessions, 50 mutation attempts/second and 200 projected updates/second, with
2,000 units, 1,000 active and one million historical incidents and ten million
notes. It proposes repeated 30-minute runs and a 12-hour soak, 5 ms normal RTT,
150 ms/1% loss degraded transport and a 20-second blackout. These inform capacity
experiments; they are not this HTTP echo probe or framework service levels.
Application transaction/receipt/disclosure assertions stay in CAD.

For a larger service profile, budget message size and per-connection reservation
together with connection counts, native/VM limits and drain behavior. Raising the
WebSocket or HTTP count constant alone is insufficient. Preserve low-cost desktop
defaults and explicit overload refusal; choose service capacities from measured
memory and owner-latency evidence.

## Protected credentials and secret references

Crypto already provides random bytes, hash/HMAC/HKDF and authenticated encryption.
Context can expose explicitly granted environment values, and secret text controls
limit presentation/inspection. None is an OS secret store or a password KDF.
Do not put database passwords, refresh tokens or encryption keys in ordinary
Config/Toml exports, CLI arguments, application logs or provider metadata.

Evaluate Windows Credential Manager/DPAPI under the exact service/user identity,
and libsecret/Secret Service on qualified Linux desktops. Default DPAPI is normally
principal/machine-bound; machine scope widens who may decrypt. Require the
noninteractive UI-forbidden path for background work. Account recovery/profile
loading and cross-host key recovery need explicit policy rather than silent
machine-scope fallback.
[DPAPI](https://learn.microsoft.com/en-us/windows/desktop/api/dpapi/nf-dpapi-cryptprotectdata).
libsecret is a maintained Secret Service client, not proof that an unattended
server has an unlocked desktop keyring. Pin its LGPL/transitive obligations if
adopted. [libsecret](https://gnome.pages.gitlab.gnome.org/libsecret/).
The published [Secret Service specification](https://specifications.freedesktop.org/secret-service/latest/)
currently labels version 0.2 a draft; select the actual implemented protocol and
daemon profile rather than treating a draft as deployed compatibility evidence.

For headless services, compare operator-provisioned OS credentials, service-manager
credential delivery and an approved external vault; desktop prompting cannot be
a startup dependency. Use logical SecretRef IDs scoped to application/service,
purpose and approved provider profile. A trusted host resolver binds the ID to
secret bytes or an OS key handle immediately before native use. Native provider
handles are provider-scoped, so transferring a Credential NativeHandle into a
PostgreSQL method would violate the existing ABI. Keep cross-provider resolution
in the trusted host, with no general Luau pointer/secret-handle bypass.

Require asynchronous/bounded operations, Locked/Unavailable/Denied outcomes,
explicit rotation/version and disposal semantics, no automatic interactive unlock,
and no default cleartext fallback. Test wrong OS identity, copied application,
locked/missing store, rollback after failed rotation, restart/recovery, restricted
logs and denied export. Encrypted-at-rest bytes do not provide authorization,
protect a compromised same-account process or guarantee GC/memory erasure.
Credential protection, storage encryption, identity verification and application
authorization remain separate contracts.

## Durable transactional local storage

Begin with existing SQLite. Snapshot mode is in-memory with a 1 MiB image; live
mode grants one dedicated 128 MiB database, exclusive process lock and DELETE
rollback journal. Async transactions, parameters, exact int64, cancellation,
integrity checking and hot-journal process-kill tests already exist. Current VFS
uses OS flush operations and reports I/O failure. This is meaningful existing
interruption evidence, not continuity or power-loss qualification. See
[SQLite's current profile](../libraries/SQLite/README.md).

Whole-file StorageService uses flushed temporary replacement and Linux directory
sync; it is not a multi-record database. A crash-left .lui-write fails installation
closed for trusted recovery. Preserve that behavior while specifying recovery,
rather than silently deleting unexplained files. A new durable journal profile
should extend the existing engine and VFS only when required; restricted DELETE
mode is not itself evidence of unsuitability or evidence that WAL is mandatory.

Define each acknowledgment precisely: accepted in memory; transaction committed
under the selected local flush profile; replicated under a named deployment policy.
A lost/canceled callback may follow commit. Applications retain operation IDs
and reconcile receipts before retry. Test process kill before journal creation,
after journal flush, during database writes and after commit/before callback;
disk full, short writes, flush/rename/delete failures, corrupt/truncated pages,
stale locks, read-only media, integrity failure, restart and bounded retention.
Compare acknowledged IDs to recovered records, including ambiguous outcomes.
Do not claim power-loss durability from process termination: it needs a reviewed
filesystem/device/cache and controlled power/interruption experiment.
[SQLite atomic commit assumptions](https://www.sqlite.org/atomiccommit.html).

Storage encryption needs key provisioning/rotation/recovery and a precise leakage
model. Compare record encryption using existing AEAD versus a maintained encrypted
database provider if whole-file/page protection is required. Record encryption
does not encrypt indexes, schema, journal metadata or arbitrary SQLite pages.
Do not write a new encrypted VFS or claim secure deletion from ordinary removal.
CAD owns continuity namespaces, authorized cache contents, peer reconciliation,
receipt policy and retention; LUI supplies reusable truthful persistence behavior.

## Native rendering interoperability

FrameSurface already bounds copied CPU frames to 1920x1080 and 8 MiB, owns
latest-frame replacement, and fences attachment/sequence changes. Existing
Presentation tickets suspend hidden sources and rebind on migration. WinUI's
private GPU presenter is not a general public renderer interoperability API.
Native buffers support 8 MiB/value, but ordinary Workers messages and one-shot
FfiBroker packets cannot carry full frames. Do not rebuild image/dock/inspection
infrastructure or route large frames through a 64 KiB actor-message channel.

MapLibre Native and its existing C FFI are representative candidates, not adopted
dependencies. The upstream [Windows build](https://maplibre.org/maplibre-native/docs/book/platforms/windows/index.html)
supports reusable core libraries; [Native FFI](https://maplibre.org/maplibre-native-ffi/)
documents image/window/texture paths and warns that pre-1.0 releases can break
ABI/API. Verify an exact artifact, platform/backend matrix and all notices before
writing another wrapper.

First spike: synthetic local tiles/geometry, one CPU offscreen frame into existing
FrameSurface, counted copies/bytes and thread affinity; no external tile service.
Then run two/four simultaneous surfaces with resize, DPI change, hide, dock
migration and destroy while rendering; forward coordinate-scaled pointer,
keyboard/focus and wheel input without moving native control behavior into Luau.
Record queue age, stale generations, owner latency, CPU/RSS/GPU resource count,
frame submission and physical paint separately. Inject renderer crash, obsolete
completion and device loss; retire/recreate a sink without losing form edits.

Only if CPU transport fails the declared workload, propose a renderer-neutral
private native sink/interoperability extension: backend/API/device compatibility,
adapter identity, cross-thread ownership, synchronization/fences, damage,
resize/device epochs and retirement. Never expose arbitrary GPU handles to
ordinary scripts or equate D3D with Vulkan/OpenGL interoperation. Document when
OS-confined process rendering is required; in-process native code cannot provide
crash/security containment. No GIS domain types belong in LUI.

## Authentication feasibility

Compare an approved existing IdP/browser or OS broker path and maintained native
OIDC/WebAuthn verification libraries. Pin verifier/crypto/transport dependencies
and test their platform support before selecting an API. Existing Crypto/TLS
primitives do not constitute an identity verifier; do not implement JWT, CBOR/
COSE, attestation, a password KDF or a new identity protocol from scratch.

For native login, evaluate external browser authorization-code/PKCE S256 with
exact redirect binding, state/nonce and bounded timeout/cancellation. A public
native client cannot keep a client secret. Browser launch and OS security-key
ceremonies require deliberate user action and an owning surface; no probe here
opens a login, creates an account or requests credentials.
[RFC 8252](https://www.rfc-editor.org/rfc/rfc8252),
[OAuth security BCP](https://www.rfc-editor.org/rfc/rfc9700).

Server verification must validate issuer, audience, signature/algorithm, validity
and transaction binding using a selected maintained implementation. Bound key/
metadata retrieval to approved issuers with cache/rotation and outage behavior;
no attacker-selected discovery URL or trust in plugin-authored Verified=true.
An ID token is not an application API bearer or an authorization grant.
[OIDC Core](https://openid.net/specs/openid-connect-core-1_0.html).
Separate protected token storage, application session/revocation and account
linking from protocol verification; CAD owns its agency/purpose/disclosure policy.

For passkeys, compare IdP-managed ceremony versus an approved relying-party
verifier with native Windows WebAuthn/qualified browser ceremony. Validate
challenge consumption, origin/RP ID, user verification, enrollment/recovery and
cross-node replay; test exact authenticator/browser/OS combinations. Windows
API availability does not qualify LUI integration or offline identity.
[Windows WebAuthn](https://learn.microsoft.com/en-us/windows/win32/webauthn/-webauthn-portal),
[WebAuthn Level 3](https://www.w3.org/TR/webauthn-3/).
Exit with an exact flow/dependency/platform decision and executable synthetic
negative cases before implementing comprehensive identity. HA origins, offline
admission and agency recovery policy remain explicit downstream decisions.

## External providers and configuration

Reuse Process and FfiBroker for selected native crash boundaries, Workers for
bounded trusted computation and owned services for asynchronous native resources.
Add persistent-provider startup/ready/health/backoff/drain semantics only where
the 30-second Process invocation profile demonstrably cannot serve the need.
Specify protocol version, frame size, queue/byte budget, request correlation,
timeouts/cancel/unknown outcomes, crash/restart and process-tree retirement.
Windows Jobs/Linux process groups are existing mechanisms; detached Linux
descendants require independently owned cgroups/container containment. Ordinary
process separation is not an adversarial sandbox, nor is a trusted worker thread.

Config already validates flat primitive defaults; Json/Binary/Messages and Toml
provide serialization. Extend with bounded nested/versioned schemas, ranges,
redacted SecretRef fields and atomic draft/validate/activate behavior as needed.
Separate data/schema validation from form rendering and provider lifecycle. Do
not introduce a generic workflow language or copy application authorization into
schema metadata. CAD's AgencyConfiguration, ProviderInstanceConfiguration and
AgencyProviderBinding remain distinct downstream records; exports cannot turn
secret material or provider connection approval into agency grants.
