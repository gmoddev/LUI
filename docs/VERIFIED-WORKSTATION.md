# Verified workstation successor candidate

This optional Linux host composition is under qualification. It does not replace
frozen V7, promote CAD M-02, or qualify operational deployment. The independent
access-token component and its original evidence remain retained. Actual run
receipts must identify exact source, package bytes, environment and fixture; a
component test or successful compile is not host/SDK qualification.

## Captured synthetic profile

Build `LUI_BUILD_VERIFIED_WORKSTATION=ON`; add `LUI_POSTGRESQL=ON` for the database
profile. Default builds acquire no mandatory identity/presentation dependency.
Source builds require the repository's existing CMake/C++/Python/OpenSSL tools
and exact dependencies; prebuilt execution does not require those build tools or
.NET. The candidate's `ldd` inventory and declared native prerequisites remain
part of recipient review.

`--workstation-profile` reads a bounded, owned, mode-0600 regular file using
`O_NOFOLLOW`. The currently implemented profile is explicitly
`SyntheticSingleWriterLinuxV1`: one loopback HTTPS connection, at most eight
captured routes, bounded 64 KiB request/reply bodies plus the existing bounded
header limits, 30-second session scopes,
100-millisecond issuer-status freshness and two-second control operations.
These bounds describe the synthetic qualification profile, not deployment sizing.
No raw/client network grant or WebSocket upgrade is admitted by this profile.

The native owner captures issuer, audience, key IDs/public keys, trust revision,
exclusive UTC profile expiry, device CA/signed CRL, server PKCS#12 credential
reference, control CA/client PKCS#12 reference, and a numeric loopback control
address with a hostname-verified HTTPS introspection endpoint. Credentials use
the existing native resolver. No secret, JWT or private key is exported through
Luau or qualification reports. Synthetic provisioning belongs to the external
test harness, not an application identity constructor.

Access tokens use the separately typed RFC 9068/8725 validation profile and
RFC 8705 `cnf.x5t#S256` against the actual verified TLS 1.3 client certificate.
The request is bound to the actual channel exporter. Desktop ID tokens, missing
confirmation and cross-certificate substitution are refused. The prior unbound
access-token API continues to refuse `cnf` rather than silently changing meaning.

The native control client obtains RFC 7662 status over authenticated mTLS and
checks the captured token's issuer, subject, client, audience, ID, expiry and
certificate confirmation. Missing, inactive, mismatched or unavailable status
denies; no healthy default is supplied. Signed device CRLs are re-read during
actual work with monotonic CRL revisions and expiry checks. This bounds known
revocation/freshness; it does not claim zero-delay knowledge of remote changes.

Trusted time uses a read-only Linux `adjtimex` synchronization/error observation
and fresh UTC/boot-time samples. Unavailable/unsynchronized/error states deny.
This is not proof of an authenticated operational time source. No time setting,
clock daemon configuration or continuous theme/health polling is performed.

## Published synthetic profile

`SyntheticPublishedSingleWriterLinuxV1` is a separately named, bounded producer
profile under qualification. The legacy `SyntheticSingleWriterLinuxV1` continues
to require server loopback policy. This does not globally remove that guard.

The published profile uses the same captured issuer/keys/CA/CRL/credentials,
certificate-bound token, actual TLS exporter, kernel time-health, issuer status,
foreground database guard, audit-provider ownership and native release path. It
adds `PeerCertificateThumbprint`: exactly one 43-character unpadded base64url
SHA-256 digest of the approved client's leaf certificate DER. Native code compares
it with the existing actually verified peer certificate. It is trusted owner
configuration, not a request header, original-IP assertion or stronger assurance.

Required existing network policy is ClientLoopbackOnly=true,
ServerLoopbackOnly=false, and one nonzero ServerPortMin=ServerPortMax. The HTTP
listener must use explicit IPv4 `Address="0.0.0.0"` on that captured port, TLS,
one connection and at most 64 KiB request/reply bodies. At binding, the existing
VM budget must be positive and no greater than 64 MiB/100 million interrupts.
Global profile expiry must be future and no more than 24 seconds from actual
native installation time; session maximum remains 30 seconds and issuer-status
freshness remains 100 ms. This is a bounded test profile, not sustained deployment.

Captured routes must be exactly GET `/entries`, GET `/operation`, POST `/note`
and GET `/receipt`. The numeric native control address and both captured
PostgreSQL provider addresses must remain loopback in the server namespace.
The PostgreSQL address check runs before provider registration/network work;
it changes no SQL, public ABI/wire protocol or credential-selection API.

For the intended Docker Desktop consumer, layer-4 publishing is separately bound
to HOSTPC 10.253.3.2:52483 with the temporary external rule restricted to client
10.253.3.1. TLS remains end-to-end to the actual client certificate. Native socket
addresses may be Docker NAT/proxy addresses and are never relabeled as the original
fiber peer. Host publish/firewall/image facts require the consumer's actual
physical qualification; namespace-socket producer tests are not a substitute.

## Authority, database and transport ordering

The opaque native authority gate implements the reviewed single-authoritative-
writer profile. All disclosure-affecting writes, including policy, eligibility,
identity-link, source/classification and note changes, must enter the same gate
before database work. Alternate administrative writers, cross-process/HA writers
and unregistered changes are outside this profile and are not silently covered.

One pending change invalidates all earlier output. Its provisional output lease
is captured **before** projection and remains blocked until that same change is
completed. An abandoned or uncertain change stays blocked. New reconciliation
cannot revive a prior lease. The runtime does not interpret agency policy or
accept an application-provided numeric epoch/`CanSend` proof.

The existing PostgreSQL provider has optional trusted-native admission hooks.
Foreground work captures the pending change, refreshes issuer/session/time checks
at admission and across waits, and performs actual nonblocking libpq send/flush
inside invalidation serialization. COMMIT uncertainty remains Unknown; cancellation
or expiry is not evidence of rollback after a send. Completion waits for queued
owned work and transaction retirement, including the separately installed audit
provider. No database transaction is retained during protected TLS delivery.

`--postgresql-audit-profile` captures a distinct existing provider instance named
`PostgreSQLAudit`; it does not switch credentials per query or fall back when user
context is missing. CAD must independently qualify its fixed least-privilege audit
role, durable intent/outcome ordering and failure withholding. This service
identity may record the original honest outcome after foreground revocation; it
must not retrieve private receipts or make fresh business decisions.

At actual TLS admission the native owner checks current session, expiry, known
revocation, source freshness, authority and database quiescence under the same
gate, with fresh checks between bounded write chunks. There is no later async
write after a boolean admission callback. Partial/error/WANT writes close as
Unknown without retry. Submitted means local socket/TLS admission, not final
recipient delivery or downstream dissemination evidence.

## Application time and remaining qualification

A fixed synthetic eligibility profile may conservatively pin independently
authoritative persisted fixture facts and bound native profile expiry no later
than their earliest exclusive expiry, token/session/trust limits and a short
fixture lease. Missing, wrong-scope or revoked source denies provisioning. Client
entitlements/training schedules cannot supply that deadline. A narrowed scope
expiry can test queued query/COMMIT/release refusal while the token remains valid.

That bound is not a dynamic eligibility producer and does not refresh a serialized
`Context.Now` for chronology, auditing or future policy windows. CAD must bind fresh
native time at the applicable request/transaction phases and document that fixed-
profile limitation. Unknown already-sent COMMIT still requires receipt reconciliation.

Actual transport, guarded PostgreSQL, least-privilege audit, cancellation/expiry
across waits, sanitizer ownership, strict declarations, SDK staging/recipient and
CAD read/note workloads need their own exact reviewed receipts. Until then this
is implementation source, not an admitted SDK. Real issuer/registration, device
PKI and custody, authoritative production revocation/time provenance, deployment
identity/provisioning and operational readiness remain owner-specific open gates.
Native presentation and the historical headless latency findings remain separate.
