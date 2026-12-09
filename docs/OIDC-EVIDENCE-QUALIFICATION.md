# IS-02A focused verification results

The [bounded ID-token adapter](OIDC-EVIDENCE.md) is implemented on the independent
identity branch. [Final source-matched CI](https://github.com/gmoddev/LUI/actions/runs/48279105587)
passes Release and ASan/UBSan on Ubuntu 24.04 x64 at
`089fa00b7b61c27ea18727c024623dcb19bca465`. The [sealed receipt](evidence/OidcEvidence-20261209.json)
records actual source, dependency, toolchain and raw-report hashes. Source blobs,
four JUnit outcomes and named assertion counts were independently checked after
download. No production deployment or platform admission is inferred.

## Executed fixtures

Each profile passes:

| Fixture | Actual result |
| --- | --- |
| Original session lifecycle | 20 named groups, 10,479 assertions; includes concurrent allocation/revocation, expiry and retirement |
| Crypto-unavailable processes | Existing RNG refusal: 4 assertions; hash refusal: 6 |
| ID-token evidence | 20 named groups, 266 assertions, including 16 actual two-thread single-use completion races |
| Entire focused run | Four CTest processes, 10,755 assertions, no unexpected failures or reported ASan/UBSan findings |

Repeated checks contribute to assertion totals; they are not 10,755 independent
security scenarios. There is no TSan, performance/SLO, full-runtime or Windows
qualification claim. Synthetic issuer/device/time inputs and disposable RSA keys
exercise real signing/verification, not live operational authentication.

The evidence fixtures cover exact issuer/client/nonce and recipient bindings;
wrong signature/key/algorithm; key-URL/critical-header refusals; required claim
types and bounded dates; strict expiry; future/stale authentication; duplicate JSON
and nesting/size/encoding bounds; captured profile immutability; trust expiry/
rollover; post-signature time failure/expiry; local Close; capacity/abandonment;
single-use concurrency; and composition into existing sessions.

Effective evidence expiry now carries token, trust and both age deadlines into
SessionStore. Two deterministic delayed-consumption cases prove a copied evidence
struct cannot extend its own declared freshness window. This does not establish
external revocation or independent CAD authorization. The post-signature tests
advance/fail the injected clock callback; they do not qualify real host time health
or freshness after actual CAD/network queues.

Final retained [Release named results](evidence/OidcEvidence-20261209/Final/Release/LastTest.txt)
and [JUnit](evidence/OidcEvidence-20261209/Final/Release/Qualification.xml),
[Sanitized named results](evidence/OidcEvidence-20261209/Final/Sanitized/LastTest.txt)
and [JUnit](evidence/OidcEvidence-20261209/Final/Sanitized/Qualification.xml)
include the original session suite after extraction of the shared TimeGuard.
Actual environment reports are alongside them. Frozen IS-01 reports remain intact.

## Retained failures and localized correction

The first candidate failed to compile a malformed-token signing fixture because
the maintained library requires an explicit error-code argument. The
[minimized compiler diagnostic](evidence/OidcEvidence-20261209/CompileFailure.txt)
is retained; no success is inferred from that attempt.

Focused review then found that OpenSSL accepts a valid first public PEM block and
leaves trailing content unread. The candidate initially retained the caller's full
input, contrary to its public-key-only constraint. A regression appends a clearly
synthetic non-key marker under a private-key block label; it contains no actual
private key or exposed credential. Both profiles fail case 14/assertion 151 in
[red source CI](https://github.com/gmoddev/LUI/actions/runs/48278054870).

A seven-line check now rejects every non-whitespace trailing byte after OpenSSL
parses the approved public key. No alternate crypto parser or key store was added.
The **byte-identical OIDC test source** passes in
[corrected-source CI](https://github.com/gmoddev/LUI/actions/runs/48278389514).
Retained [red result](evidence/OidcEvidence-20261209/Red/Release/LastTest.txt) and
[corrected result](evidence/OidcEvidence-20261209/Corrected/Release/LastTest.txt)
have Sanitized/JUnit counterparts. This is an input/custody constraint correction
in trusted host configuration, not demonstrated unauthorized login or an OpenSSL
vulnerability claim. The later freshness tests have their own final source pin.

## Exact next boundary

IS-02B is a maintained complete authorization-code intake path for one declared
provider profile: state/redirect/PKCE binding, approved token endpoint/metadata,
ownership/cancellation and rotation/outage behavior. Nonce validation here does
not implement that flow. The successor [managed-host composition](IDENTITY-CODE-FLOW-QUALIFICATION.md)
now qualifies a bounded client-local path; authoritative server intake remains open.
Actual device/channel evidence, time-health acquisition, source revocation delivery
and protected refresh/key consumers still require
reproducible profiles. No source selection or timestamp becomes trusted through a
caller flag. Publisher trust remains separate from operator identity.

Only after a reviewed runtime bridge and immutable successor SDK may CAD exercise
its existing internal one-read/one-note ingress path. CAD retains policy, personnel
eligibility, agency scope, durable audit and recipient-specific disclosure; actual
transport-byte invalidation remains a separate gate. Agency officials maintain
authoritative personnel records and approved configuration, while software must
enforce verified evidence and restrictions. The agency is not assigned missing
runtime controls merely because integration work remains.

No SDK/V7 artifact, CAD source/admission, active endurance fixture or presentation
workload was modified. All qualification ran in GitHub cloud; no physical worker
lease was acquired. The unrelated credential incident remains separate and its
credential was neither accessed, reproduced nor rotated. These tests establish
no operational authentication, CJIS compliance or PSAP/deployment readiness.
