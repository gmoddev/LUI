# IS-01 focused qualification

The [implementation plan and host contract](IDENTITY-SESSIONS.md) are implemented
as a Development candidate on the independent `identity-sessions` branch. The
[receipt](evidence/IdentitySessions-20261209.json) pins actual tested source
`8c81c1a9c8233932369aba52c3c0bf8e585e54eb`, dependency/toolchain versions, named
results and artifact hashes. Later evidence-only commits do not change that pin.

## Demonstrated results

[Exact-source CI](https://github.com/gmoddev/LUI/actions/runs/48274170778) passes
both Release and Debug with ASan/UBSan on GitHub Ubuntu 24.04 x64, GNU 13.3.0,
CMake 3.31.6 and distribution OpenSSL `3.0.13-0ubuntu3.16`. This is not a Windows
or full-LUI qualification. Existing runtime/ABI/SDK defaults are unchanged; only
the standalone component was built in this focused profile.

Each profile passes 20 named lifecycle groups (10,479 assertions), a separate
random-provider refusal process (4) and hash-provider refusal process (6).
Assertions include repeated allocation/retirement checks, not 10,489 independent
security scenarios. No sanitizer finding was reported in these fixtures; TSan,
whole-process/runtime security and cryptographic strength qualification are not
inferred. Original source blob hashes, three JUnit results and named/count output
were independently checked after download. Scoped raw results are retained:

- Release [named results](evidence/IdentitySessions-20261209/Release/LastTest.txt),
  [JUnit](evidence/IdentitySessions-20261209/Release/Qualification.xml),
  [actual environment](evidence/IdentitySessions-20261209/Release/Environment.txt).
- Sanitized [named results](evidence/IdentitySessions-20261209/Sanitized/LastTest.txt),
  [JUnit](evidence/IdentitySessions-20261209/Sanitized/Qualification.xml),
  [actual environment](evidence/IdentitySessions-20261209/Sanitized/Environment.txt).

Coverage includes exact recipient/resource binding, parent and dual-clock expiry,
fresh checks after simulated time advancement, terminal unavailable/rollback/
discontinuous clocks, capacity/reclamation, restart, retained caller tokens,
concurrent capacity and real two-thread validation/revocation races. A validation
that wins the local mutex can succeed before revocation; subsequent validation
denies. No copied snapshot is claimed to stop an already queued network send.

The initial two-process candidate also passed; review then added exception-safe
candidate-token cleanup and an explicit hash-provider failure fixture. No failed
native qualification was observed or suppressed. The preferred Linux SSH host was
unreachable and MiniVPS lacked the development toolchain; neither was modified.
The physical Windows worker was held by packaging and was not acquired. Cloud
qualification avoided the active CAD endurance and presentation hosts/fixtures.

## Exact next executable slice and remaining prerequisites

IS-02 is one maintained verifier adapter for one approved OIDC authorization-code/
PKCE profile, using synthetic keys/tokens and negative transaction-binding cases.
The successor [IS-02A result](OIDC-EVIDENCE-QUALIFICATION.md) now qualifies the
bounded pinned-key ID-token adapter. Complete maintained flow and runtime intake
remain separate from these historical IS-01 results.
Before choosing its package, settle the concrete native versus existing OS/IdP
broker boundary and exact dependency/license/platform evidence. No new CLR/service
runtime, proprietary token protocol or handwritten JOSE/WebAuthn verifier is
justified by this session core. IdP-managed FIDO2/passkeys can remain within that
OIDC provider flow; an authentication-method claim is not device attestation.

Operational intake additionally requires actual issuer/client registration and
approved account mapping, trusted fresh time health, accepted device/channel
evidence, challenge consumption and authoritative revocation delivery. Local
RevokeIdentity clears current records only; it cannot reject a later replayed
identity assertion or disable an account by itself. Re-verification/fresh intake
remains mandatory. Protected refresh/signing-key consumers need actual native
custody profiles; PostgreSQL secret delivery does not qualify those consumers.

After verifier/time/device evidence, review an immutable successor runtime bridge
and SDK before CAD consumes it. Then exercise CAD's existing one-read/one-note
path, after-wait expiry, durable refusal auditing, unknown outcomes and actual
fresh disclosure at byte admission. M-02's trusted synthetic admission does not
authorize a changed SDK, a listener or operational authentication. A separate
transport release fence remains required even if session validation succeeds.

The application-packaging campaign was contacted under the owner's coordination
instruction. Its inspected source uses existing EVP Ed25519 for publisher trust;
this candidate uses existing EVP/RAND and adds no competing key parser/custody
service. Shared key custody remains a future consumer-specific integration, not
an inferred completed capability or trust equivalence.

CAD retains permissions, CJIS eligibility, agency policy and disclosure. Agency
officials maintain authoritative personnel records and approved configuration;
neither duty replaces missing software verification/enforcement. Deployment
owners establish the actual identity, key, time, encrypted storage and transport
profile. Synthetic acceptance here establishes no operational authentication,
deployment readiness, compliance or PSAP production claim. Frozen V7 and all CAD
admission restrictions remain unchanged.
