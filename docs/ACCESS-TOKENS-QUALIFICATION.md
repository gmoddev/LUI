# Native access-token component qualification

The [Development component](ACCESS-TOKENS.md) passes its bounded Linux profile at
`32a60c98dda536bdef6a77c2b5b217bcb44ca14a`.
[Exact-source CI](https://github.com/gmoddev/LUI/actions/runs/48526670093) and the
[sealed receipt](evidence/AccessTokens-20261210.json) retain source, report and
component-package hashes. This is a trusted C++ component result, not an installed
headless bridge, admitted successor SDK or CAD ingress result.

## Actual results

Both Ubuntu 24.04 x64 cohorts pass: native Release, and Debug with ASan/UBSan.
Each executes five CTest processes:

| Exercised component | Per-profile result |
| --- | --- |
| Signed API access tokens and owned local references | 22 named groups, 192 assertions |
| Existing session lifecycle | 20 named groups, 10,479 assertions |
| Existing ID-token adapter | 20 named groups, 266 assertions |
| RNG/hash refusal processes | 10 assertions |
| Total native fixtures | 10,947 assertions, zero failed/skipped CTest processes |
| Existing managed flow against native oracle | 19 groups, 202 assertions, zero owned native processes at exit |

Counts include repeated checks, not thousands of independent security scenarios.
No exercised native sanitizer finding was reported; managed code runs Release in
both cohorts. These are not TSan, full-runtime, operational or Windows results.
Actual compiler/OpenSSL/.NET versions and runtime dependencies are retained rather
than inferred from the runner name.

The [Release native report](evidence/AccessTokens-20261210/Release/LastTest.txt),
[JUnit](evidence/AccessTokens-20261210/Release/Qualification.xml) and
[managed case report](evidence/AccessTokens-20261210/Release/ManagedQualification.json)
have matching [Sanitized reports](evidence/AccessTokens-20261210/Sanitized/LastTest.txt).
The receipt distinguishes original-download and retained hashes; only a missing
terminal newline in managed JSON is added for text storage. No result is changed.

Cases cover actual RSA signature verification; distinct access/ID-token typing;
mandatory claims; wrong issuer/resource/key/algorithm; unsupported proof-of-
possession and token-selected metadata; malformed JSON/UTF-8/compact encoding;
post-signature and delayed-consumption expiry; missing/faulted time; recipient
binding; bounded capacity; retained snapshots; owner/reference retirement; and
actual two-thread capacity and local validation/revocation ordering. Synthetic
host inputs and a disposable signing key do not establish device possession,
human identity, host-time health or external revocation. A deliberate bearer-reuse
case confirms that local reference revocation is not JWT replay prevention.

The first candidate at `a13babae755a3f93e8548b61b8bbea40bfb4d3ab` also passed both
profiles ([retained CI](https://github.com/gmoddev/LUI/actions/runs/48526410005)),
with 20 access-token groups/180 assertions. Source review then made owner clock
faults visible in existing statistics and added two explicit clock/reuse groups.
The final cohort also captures the Development package. No failed qualification
attempt occurred in these two cohorts or was relabeled as passed.

## Reproducible component artifact

Each CI artifact contains `AccessTokenComponent.tar.gz`: the three public C++
headers, two static libraries, exact focused source archive, required notices,
source/environment maps, qualification dependency inventory and a per-file
SHA-256 manifest. The receipt pins both profile archives separately. These are
Development component artifacts; the instrumented archive needs its sanitizer
runtime and is not a deployment alternative to Release.

After download, all 26 recorded source entries per profile were compared with Git
blobs at the tested pin. All 15 package manifest members, public headers and
nested source-archive files were checked, including path/type safety. Packages and
unmodified raw downloads remain locally under
`build/identity-evidence/48526670093`; small raw reports are committed alongside
the receipt. GitHub's captured artifacts have 90-day retention. No independent
recipient, binary reproducibility or full SDK closure qualification is inferred.

The focused source build needs CMake 3.24+, a C++17 compiler, Threads and the
recorded distribution OpenSSL 3 development closure; JSON/jwt-cpp use the existing
hash-pinned dependency mechanism. Native component building itself requires no
CLR, Luau runtime or UI backend. Reproduce the full affected regression cohort
with the existing workflow; the managed regression additionally needs its
already-declared locked .NET SDK/runtime/package profile. Source-build tools are
not imposed on frozen prebuilt V7 recipients.

```sh
cmake -S native/security -B build/security -DLUI_BUILD_ACCESS_TOKENS=ON -DLUI_BUILD_OIDC_VERIFIER=ON -DLUI_BUILD_IDENTITY_FLOW_ORACLE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/security --parallel 2
ctest --test-dir build/security --verbose
```

Use the checked-in workflow for exact sanitizer flags, managed regressions,
environment capture and package sealing. No toolchain was installed or machine-
wide setting changed on either physical Windows host; qualification used the
established GitHub cloud workflow and acquired no physical-worker lease.

## Exact next boundary

`LuiHeadlessHost` remains the intended OAuth2 resource-server owner. The component
does not link into it or expose a public runtime API. IS-03 still needs actual
host-owned device/channel evidence, trusted fresh time-health and authoritative
revocation/freshness producers. With those absent, there is no enabled host intake
to substitute client strings, caller flags or a desktop verification result.

IS-04 must integrate those producers with native resource ownership, cancellation
and retirement, then seal/review an immutable compatible runtime SDK. IS-05 must
enforce fresh transport-byte release/invalidation after waits; a session snapshot
is insufficient. Issuer/provider registration, account/client mapping, live
rotation/outage behavior, TLS/custody, deployment identity and provisioning retain
their own evidence requirements.

Frozen V7, CAD M-02 Provisional status, original sustained refusals, native
presentation findings and all previous admission restrictions are unchanged.
Neither CAD nor presentation fixtures were accessed. The unrelated credential
incident remains separate, with no exposed value accessed or reproduced. There
is no operational authentication, compliance or production-readiness promotion.
