# Identity and secure session infrastructure campaign

Development candidate; independent `identity-sessions` worktree based on
`95475dffcd306f398f191f76020c05e74354a2bf`. Frozen V7, CAD admission, presentation
and retained CAD endurance evidence are unchanged.

Actual focused results and limitations: [IS-01 qualification](IDENTITY-SESSIONS-QUALIFICATION.md).
The successor [IS-02 evidence adapter](OIDC-EVIDENCE.md) selects the maintained
native verifier; its own qualification is separate from the frozen IS-01 receipt.
The [managed-host flow successor](IDENTITY-CODE-FLOW.md) qualifies bounded client
composition, while the native authoritative server's complete intake remains open.

The intended native service owner is now selected as an OAuth2 resource server.
The separate [signed access-token/session component](ACCESS-TOKENS.md) has a
[bounded Linux result](ACCESS-TOKENS-QUALIFICATION.md). The separately pinned
[synthetic Linux host/SDK qualification](VERIFIED-WORKSTATION-QUALIFICATION.md)
now covers actual producer, guarded database and native byte-admission paths.
The [public-wrapper supplement](WORKSTATION-WRAPPER-QUALIFICATION.md) closes the
later CAD-discovered import-purity defect with actual public-module execution.
CAD consumer admission and real deployment producers remain independent gates.
The [published-profile successor](PUBLISHED-WORKSTATION-QUALIFICATION.md) fixes
the later closing-response serial defect and qualifies a separately bounded
non-loopback producer; physical consumer evidence remains independent.
It does not reuse the desktop ID token as an API bearer or change frozen V7.

## Requirements and existing capabilities

Primary downstream requirements: PSAP-CAD `fbcda97f5c2366f27cf9308e0d47dd40b8a3c6df`,
`Docs/VerifiedIngressSlice.md`, prepared against Operations `6334d39`. Its first
path is one internal read and one note command, with real trusted identity intake,
session/device/time validation, expiring bindings and fresh output enforcement.
CAD remains the primary application qualification consumer; do not build another
transactional reference application.

| Inspected existing source | Reuse and actual gap |
| --- | --- |
| `native/standard/Crypto.cpp`, `CryptoAlgorithms.cpp`, `libraries/Crypto` | CNG/OpenSSL random, SHA/HMAC/HKDF and AEAD primitives. Not an OIDC/WebAuthn verifier, protected session authority or token custody system. Optional public Crypto is absent from frozen V7. A Windows libcrypto dependency does not establish that public service. |
| `cmake/OpenSsl.cmake` | Existing maintained OpenSSL 3 dependency and platform selection. Reuse it; this slice adds no crypto library, parser or runtime. Windows uses the repository pin; Linux uses distribution OpenSSL 3 and must record the actual version. |
| `native/credentials/Resolve.{h,cpp}`, `tests/postgresql/Credentials.py` | Native bounded secret consumer, UI-forbidden Windows DPAPI and supervisor credential delivery. PostgreSQL integration is qualified only for recorded identities/profiles. No generic secret getter, refresh-token vault or signing-key consumer is implied. |
| `tools/headless/ServiceHost.cpp`, native owned resources | Lifecycle, captured grants, cancellation and retirement. Not authenticated principal/session/device evidence. |
| Performance clock, scheduler `steady_clock`, PostgreSQL recording timestamps | Existing elapsed measurement and recorded timestamps. Not qualified security time health; `steady_clock` alone need not include system suspend. |
| CAD Authorization/Envelope/Operations/disclosure | Application scope, policy revisions, independent eligibility, audit/receipts and classification. None belongs in LUI. Supplied facts are not authenticated merely because a domain validator accepts them. |

## Concrete incremental implementation plan

1. **IS-01, this candidate:** host-only bounded session/handle lifetime and local
   revocation component, OpenSSL CSPRNG, exact opaque bindings, fresh time-source
   reads after acquisition of its own mutex. Qualify with deterministic synthetic
   identity/time fixtures and real crypto. No login or downstream admission.
2. **IS-02:** select one maintained verifier and one declared OIDC code/PKCE flow
   at the trusted host boundary. Compare native maintained OIDC/JWT integration
   with an existing OS/IdP broker; a managed broker requires an explicit runtime
   and deployment justification. Do not write JWT, JOSE, CBOR/COSE or WebAuthn
   verification. The bounded successor now selects jwt-cpp as documented above.
   Pin the selected dependency and qualify issuer/audience/algorithm,
   key provenance/rotation, validity, nonce/state/transaction binding and outages.
   ID tokens are authentication evidence for their intended flow, not CAD API
   bearers or authorization. Complete maintained flow/broker integration remains open.
3. **IS-03:** bind verified principal evidence to an actual device/channel profile;
   qualify time-health acquisition and authoritative revocation/freshness sources.
   OS clock sampling does not establish health. IdP authentication-method claims
   alone are not device attestation. Qualify required key/refresh-token consumers
   through existing native credential resolution, not Luau strings or manifests.
4. **IS-04:** expose only the narrowly admitted generic runtime bridge with owned,
   nonforgeable session references, cancellation and retirement. Review immutable
   successor SDK/package and platform evidence before CAD consumes it. Keep V7
   as its unchanged Operations baseline. No private framework copy in CAD.
5. **IS-05:** qualify transport-bound release/invalidation after queue/DB waits.
   CAD reprojects/rechecks current policy/disclosure; LUI enforces actual connection
   ownership and byte-admission invalidation. A preflight boolean or copied session
   snapshot cannot fence a later write. The bounded Linux single-writer profile
   has actual native evidence; CAD's consumed application/disclosure path and
   broader deployment profiles remain independently unqualified.

No extra services, session database, distributed cache, directory, IdP, policy DSL,
certification scheduler or account provisioning system is introduced. Each step
must demonstrate its producer and consumers before a broader capability claim.

## Implemented IS-01 host contract

`native/security/Sessions.h` is a Development C++ component, optionally linked as
`LuiSecurity`; it changes no public native ABI, Luau types, SDK or runtime default.
The trusted host API has Create/Validate, IssueHandle/ResolveHandle, Revoke,
RevokeIdentity, Clear and bounded statistics. Callers do not reconstruct crypto.

Create accepts a **trusted host's already accepted** provider/issuer/subject and
authoritative identity expiry plus exact audience/device/channel bindings. It
does not verify them. It is deliberately unavailable to untrusted Luau, plugin,
network JSON or manifest callers; adding such a path without IS-02/03 is unsafe.
No `Verified=true`, roles, permissions, agency or CJIS eligibility field exists.
The host must not use caller-authored device/channel strings as accepted evidence.

Tokens are 32 random bytes from OpenSSL `RAND_priv_bytes`; allocation or hashing
failure refuses issuance with no weak fallback. SHA-256 digests, not bearer bytes,
are retained in the store. This is an in-process opaque identifier, not a new
identity or wire protocol. Bearers still need protected transport/custody and must
never be logged. Caller buffers and library/OS copies have independent lifetimes;
this component does not promise complete process-memory erasure or same-account
process isolation.

Session lifetime is the lesser of requested duration and accepted identity expiry.
Handle lifetime is additionally bounded by the parent session's wall and elapsed
deadlines. Every Validate/Resolve reads time afresh under the serialization mutex;
checks are valid only at that point. Handles bind exact purpose/resource/revision,
parent session and audience/device/channel. A binding revision is an opaque host
value, not an application policy evaluator. Handles can be reused until expiry or
revocation; they are not one-shot challenges, mutation receipts or idempotency IDs.

The injected TimeSource is a required trusted host dependency: fresh UTC and a
nondecreasing elapsed clock **including suspend**, with false on unavailable
required time health. No default unqualified source is silently installed.
`ReadSystemTime` observes Linux CLOCK_REALTIME/CLOCK_BOOTTIME or Windows precise
UTC/GetTickCount64; it does not establish trusted synchronization, uncertainty,
authenticated time, boot identity or deployment readiness. Other platforms refuse
that helper until a supported profile exists. The source must outlive the store,
return promptly without re-entering it, and be qualified for the deployment.

Rollback, cumulative UTC/elapsed divergence beyond the configured bound, invalid
time or source unavailability clears all sessions/handles and permanently faults
that store. Re-establish host time trust and create a new store; Clear cannot undo
a fault. Drift tolerance is a deployment profile input, not permission to relax
authoritative expiry. No background renewal, idle extension or automatic recovery
is implemented. Reacquisition requires fresh accepted identity evidence.

Revocation is serialized with local validation and removes child handles before
returning. Already copied snapshots do not become revocable objects or send
permits. Source/IdP revocation delivery, cross-process/HA propagation and actual
network release fencing remain absent. Process restart intentionally invalidates
all tokens; acknowledged CAD command identity/recovery remains a separate concern.
RevokeIdentity invalidates current local records, not future intake: it is not an
account-disable denylist, challenge-consumption store or replay detector. Before
any new Create, the host must obtain fresh acceptable evidence, including required
revocation checks. Keeping an old identity struct does not satisfy that obligation.

Capacity defaults to 256 sessions/1,024 handles, with hard maxima 4,096/16,384 and
bounded string lengths; lifetime has a 24-hour hard maximum. Invalid configuration
refuses creation. Expired entries are reclaimed on allocation. Bounded scans favor
simple ownership; no throughput or production sizing claim has been established.
Typed refusals carry no principal, bearer or imported claims. Application owners
must catch allocation exceptions at their ordinary nonmodal host failure boundary.

## Responsibility and packaging coordination

| Owner | Responsibility |
| --- | --- |
| LUI | Correct generic verifier/crypto adapters, secure resource lifetime, truthful time/error contracts, bounded native custody and actual transport ownership. Missing controls remain gaps, not agency configuration tasks. |
| CAD | Account linkage, independently authorized eligibility, scoped agency/purpose authorization, authoritative expiry/revocation, classifications, fresh disclosure, durable audit/receipts and source restrictions. |
| Agency officials | Authoritative personnel/certification records, eligibility approval and supported local configuration. CAD must not derive certification validity from generic state schedules. |
| Deployment/infrastructure owner | Approved IdP/client registration, actual service identity, credentials/trust roots, time health, encrypted storage/transport, recovery and revocation delivery through qualified supported profiles. |

Coordination was requested with the application-packaging campaign. Its inspected
candidate uses existing OpenSSL EVP for Ed25519 publisher verification and
host-selected trust. This component reuses OpenSSL random/hash APIs and adds no
key-file parser/store. Publisher trust must never imply operator identity or CAD
authorization; identity trust roots must never authorize package publishers.
Common protected key consumers may be factored only when both actual consumers
demonstrate the same requirement. Neither branch nor candidate evidence is adopted
merely by reading it. No active packaging/presentation/endurance job is interrupted.

## Reproducible focused qualification

From this checkout on a supported Linux/OpenSSL 3 development host:

```sh
cmake -S native/security -B build/security -DCMAKE_BUILD_TYPE=Release
cmake --build build/security --parallel 2
ctest --test-dir build/security --verbose --output-junit Qualification.xml
```

Windows uses the existing pinned OpenSSL profile; pass its existing matching
`LUI_OPENSSL_INSTALL_ROOT` and a Visual Studio x64 generator, or let the ordinary
repository OpenSSL build execute on an admitted worker. No toolchain install or
active-worker takeover is authorized by this component.

Named fixtures cover exact bindings, expiry boundaries, after-wait checks, parent
expiry, capacity/reclamation, token tampering, local/identity revocation, terminal
clock faults and cumulative drift, integer bounds, restart, real random tokens,
retirement while caller tokens remain retained, actual concurrent capacity and
validation/revocation races. Separate processes deny unavailable random/hash
providers. The system-time case is only an observation smoke test. Synthetic
identity fixtures establish no operational authentication, device or time trust.
Retain commands, actual dependency/toolchain versions, source hashes, full named
results, failed runs and qualification limitations with the result receipt.

Source guidance: [OIDC Core](https://openid.net/specs/openid-connect-core-1_0.html),
[OAuth security BCP](https://www.rfc-editor.org/rfc/rfc9700.html),
[OpenSSL RNG](https://docs.openssl.org/3.0/man3/RAND_bytes/),
[Linux clock semantics](https://man7.org/linux/man-pages/man2/clock_gettime.2.html),
[Windows elapsed clock](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-gettickcount64).
