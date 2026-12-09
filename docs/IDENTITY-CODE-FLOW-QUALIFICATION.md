# IS-02B managed code-flow qualification

The [optional managed-host adapter](IDENTITY-CODE-FLOW.md) passes its bounded
protocol-composition profile. [Exact-source CI](https://github.com/gmoddev/LUI/actions/runs/48285451805)
tested `b959719eb7e6f13abf7182843a97c0123bf9af96` with repository-pinned .NET SDK
10.0.402, explicitly pinned .NET 10.0.16 test runtime and locked package restore.
The [receipt](evidence/IdentityCodeFlow-20261209.json) records source/dependency/
artifact hashes, actual environment and intermediate cohorts. It changes no gate.

## Demonstrated results

Both Ubuntu 24.04 x64 cohorts pass:

| Executed surface | Result per cohort |
| --- | --- |
| Managed code-flow composition | 19 named groups, 202 assertions |
| Native session/verifier regressions | Four CTest processes: 20 session groups, 20 ID-token groups, two crypto-refusal processes; 10,755 assertions |
| Owned qualification processes | Zero at every managed case boundary and final exit; clean native oracle exit and empty stderr required |
| Native instrumentation | Release and ASan/UBSan cohorts report no exercised native sanitizer finding; the managed component runs Release in both |
| Dependency closure | Locked four-package restore matches committed lock files; required license notices exist in output and their hashes match source |

The [Release case report](evidence/IdentityCodeFlow-20261209/Release/ManagedQualification.json)
and [native results](evidence/IdentityCodeFlow-20261209/Release/NativeLastTest.txt),
[second managed report](evidence/IdentityCodeFlow-20261209/Sanitized/ManagedQualification.json)
and [instrumented native results](evidence/IdentityCodeFlow-20261209/Sanitized/NativeLastTest.txt)
retain all names/counts. Native JUnit, actual environment and binary/runtimeconfig/
license hashes are alongside them. Source pins and results were independently
checked after download. Counts include repeated assertions, not thousands of
independent security scenarios.
The committed managed JSON reports add one terminal newline for text storage;
the receipt distinguishes original-download and retained hashes and verifies that
only that byte and no result changed. Native reports remain byte-identical.

The managed library generates state and PKCE S256. The in-memory provider checks
the actual verifier/challenge and pinned token-request fields, then signs a
synthetic token using maintained .NET RSA. The actual C++ verifier owns the nonce
and validates the token. No fabricated accepting verifier or client-authority
Boolean substitutes for signature validation. The stdin oracle is test-only,
local, owned and absent from normal builds/SDKs. It proves no production bridge,
CAD endpoint or protocol for forwarding workstation ID tokens to a server.

Cases cover wrong state/recipient/callback origin-port-path, duplicate parameters,
wrong response issuer, provider refusal, pre-send cancellation, ambiguous in-flight
cancellation/I/O, concurrent disposal, token-response redirects/JSON/type/size,
missing ID token, wrong signature/nonce, native expiry after response, local expiry
before send, trust revision mismatch, concurrent callback single use, abandonment
and invalid-profile ownership cleanup. Fixed outcomes expose no provider details.
An unknown-outcome case models a request that may have been issued; it does not
prove an actual IdP's redemption state after lost acknowledgement.

Earlier functional, cleanup and locked-runtime cohorts all passed and are listed
with exact pins. The first exploratory cohort did not yet assert native exit
status; it is not used to claim the later strict retirement checks. Later changes
drop owned PKCE/state references after drain and withhold an expired authorization
URL. They are lifetime/custody behavior, not evidence explaining CAD's memory slope
or a claim of secure erasure. No qualification failure was suppressed.

## Scope and next executable work

This is preparation for LUI's existing managed desktop-host family, qualified via
headless .NET on Linux. It adds neither CLR to the native authoritative CAD server
nor a mandatory managed host to GTK. Native Windows/browser execution, actual
redirect delivery, shared-workstation account selection and active-human identity
remain unqualified. No browser, listener, live IdP or operational credential was used.

The next admission packet must identify the exact host-owned browser/callback and
native verifier bridge, its ownership/cancellation/evidence APIs and immutable SDK
profile. The authoritative server's standards-based relying-party/API-token intake
needs its own decision and proof; a desktop result is not server authentication.
Real provider registration, metadata/key rotation/outages, time health, device/
assurance, source revocation and protected custody still require qualification.
Then CAD can consume admitted generic facts in its existing internal read/note
path, enforce current eligibility/agency policy, record durable access and prove
fresh disclosure at actual byte admission.

Generic identity/crypto belongs in LUI. CAD retains public-safety permissions and
disclosure. Agency officials maintain personnel records and approved configuration;
deployment owners establish actual identities, roots, transport/storage encryption,
time and recovery through supported profiles. Those duties never replace required
software verification. No training scheduler or personnel database is introduced.

V7, CAD admission/source and prior security/performance findings are unchanged.
Qualification used GitHub cloud only; the active endurance/presentation hosts and
physical worker were not accessed. Credential-incident handling remains separate,
with no value reproduced or rotation attempted. These results establish no
operational authentication, CJIS compliance or deployment/PSAP readiness.
