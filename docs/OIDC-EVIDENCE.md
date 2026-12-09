# IS-02 bounded OIDC ID-token evidence adapter

Development candidate on `identity-sessions`, following the
[IS-01 plan](IDENTITY-SESSIONS.md). This is an offline pinned-key verifier and
single-use native nonce exchange, not a complete OIDC client, login service or
CAD authorization boundary. Frozen V7 and downstream admission remain unchanged.

Actual results and retained failures: [IS-02A qualification](OIDC-EVIDENCE-QUALIFICATION.md).

## Dependency choice and implementation boundary

Use **jwt-cpp 0.7.3**, immutable revision
`f573f993c9a85cd919a430a5a7a2b7bbb9036a93`, MIT. Its source archive SHA-256 is
`d24f49f05e18f283935f511af0f62f73a042d512123a1865a8ce929f56a52735`.
[Identity dependency pins](../native/security/IdentityDependencies.json) and the
[MIT notice](../third_party/licenses/JwtCpp.txt) are retained. The current release
includes an upstream base64 padding recursion correction; older copies are not
silently substituted. A version pin is not a guarantee of no vulnerabilities.
Dependency updates require review and rerunning affected fixtures.

The adapter reuses existing nlohmann JSON 3.12.0 and OpenSSL 3 selection. No new
language/runtime, identity protocol, IdP, directory, JOSE implementation or custom
cryptographic primitive is added. FetchContent uses archive hashes and header-only
selection; upstream examples/tests/picojson/package managers are not pulled in.
The library supplies decoding, RS256 verification and standard claim validation.
The adapter adds bounded JSON parsing through nlohmann callbacks, strict profile
constraints, local exchange ownership and fresh host time. There is no source
patch to jwt-cpp. Unknown signing-key IDs do not trigger network discovery.

A maintained .NET identity adapter remains an alternative for a host that already
requires that runtime; adding CLR solely for this native slice was not justified.
OS/IdP broker and maintained code-flow client selection remain separate work.
This JWT dependency alone is not a complete OIDC implementation. IdP-managed
passkeys/FIDO2 can participate in a future flow, but no Microsoft, Google, Android,
Samsung, WebAuthn, MFA/assurance or real-device compatibility is established here.

## Small public C++ surface

`OidcVerifier(TimeSource, OidcProfile)` captures one immutable host-approved trust
revision. `Begin(Binding, Exchange)` creates a move-only native exchange.
`Exchange.GetNonce()` supplies a fresh 256-bit random nonce encoded as an opaque
OIDC string. `Exchange.Complete(IdToken, ExpectedBinding, Evidence)` consumes that
exchange on the **first attempt**, including malformed tokens or wrong bindings.
No client table, nonce string alone or arbitrary `Verified=true` constructs the
exchange. The C++ API is trusted-host-only; no public native ABI, Luau service,
manifest grant, listener or SDK packaging is added.

The host must send that nonce in its maintained OIDC authorization-code flow,
validate state/redirect/PKCE and obtain the ID token through the approved token
endpoint. Those steps are **not implemented by this adapter**. It never treats an
access token, email address, publisher signature or successful TLS connection as
an application login. Binding strings must come from trusted host/device/channel
composition, not caller JSON. This component checks exact bindings; it does not
prove device possession, attestation, channel binding or transport ownership.

The profile's ClientId is the signed OIDC audience. Binding.Audience is a separate
trusted local recipient scope; it is never inferred from an ID-token claim.

Successful output contains provider/issuer/subject, effective expiry, captured
recipient binding, trust revision, issued time and authentication time. It has no
roles, permissions, agency, purpose-of-access eligibility or disclosure decision.
Unknown claims are not returned. `auth_time` alone is not an assurance decision.
The focused fixture passes the resulting identity into existing SessionStore;
that proves local composition with synthetic bindings, not CAD ingress admission.

Evidence expiry is the earliest token expiration, trust-profile expiration,
issued-time age deadline and authentication-age deadline. Delaying consumption
cannot extend those bounds merely because a copied identity struct still exists.
Existing SessionStore refuses that evidence once its effective deadline arrives;
runtime/session authorization still needs independently current policy and source
revocation. These short evidence lifetimes are the declared Development profile,
not a claim that all agency session policies have been selected.

## Narrow selected profile

- One exact HTTPS issuer and client ID, fixed provider/revision, mandatory trust
  expiry, one to eight unique key IDs and host-approved public PEM keys.
- Only RS256 with RSA keys from 2,048 through 8,192 bits. No HMAC fallback, token-
  supplied key material, URL fetch, certificate-chain inference or alternate
  algorithm selection. PEM loading is explicitly noninteractive and accepts only
  the public-key input profile. No private key is required by the verifier.
- Header permits only alg/kid and optional exact `typ=JWT`. `kid` is mandatory.
  Unsupported critical headers, embedded keys, key URLs and access-token typing
  are refused. This is a deliberately narrower profile than general JOSE/OIDC.
- `iss`, string `aud`, nonce and optional `azp` must match the captured profile and
  exchange. Audience arrays are not supported by this first profile. `sub` is a
  nonempty bounded string; it is not an email/account-permission mapping.
- exp/iat/auth_time are mandatory integer NumericDates; optional nbf is also type-
  and range-checked before library chrono conversion. Dates are positive and
  before 2100. Floating dates, oversized integers and duplicate JSON members are
  refused. JSON depth is at most eight, token size 32 KiB and encoded header 2 KiB.
- Authoritative expiration is strict: `now >= exp` denies, including equality.
  No expiry leeway is added. Future iat/nbf/authentication and impossible chronology
  deny. Token/authentication ages are capped by the declared profile, each from
  one through 3,600 seconds; defaults 300. These are protocol freshness bounds,
  not state personnel certification schedules or CAD access grants. Future flow
  construction must request authentication age accordingly.

## Time, lifecycle and revocation

Sessions and verification share the small TimeGuard extracted from the existing
session code. Existing constructor/API semantics remain; the original session
suite must run with every verifier qualification. The guard detects rollback,
unavailable time and cumulative UTC/elapsed discontinuity. It does not establish
initial clock trust. A shared TimeSource must serialize its own cross-consumer
access, include suspend, and report unavailable required health; it outlives all
consumers and pending exchange objects.

The maintained verifier checks the signature **before** invoking our fresh-clock
adapter for claim validation. Expiry, age, trust revision lifetime and exchange
deadlines are enforced with that post-signature sample. A failure there withholds
evidence. These are deterministic fixture checks; actual host synchronization and
device evidence still require qualification.

At most 32 unconsumed exchanges exist per verifier. Each expires after at most
120 seconds, additionally capped by profile expiry and checked using UTC and
suspend-inclusive elapsed time. Completion or destruction retires its slot.
An expired abandoned object remains owned/counted until completion/destruction;
the future host bridge must retire it on cancellation/timeout. There is no timer
service, cache or distributed challenge registry. One mutex serializes completion,
capacity and Close, so concurrent replay on the same native exchange has one winner.
Public operations are synchronous, bounded by the input/key profile; no remote IO
or UI occurs under that mutex. Host code catches ordinary allocation exceptions.

Close is terminal for the captured verifier and its outstanding exchanges; a new
trust revision requires a new instance. It does not revoke already issued session
records or erase copied evidence. The host must coordinate actual source revocation,
fresh intake, SessionStore invalidation and CAD policy generations. No IdP event
delivery, durable replay store, cross-process propagation or transport-byte fence
is established by this local object lifetime. Old evidence is not reusable login
authority merely because its C++ struct remains in memory.

There is no refresh-token/signing-key custody implementation. Provider public
trust roots, protected credentials and operator authorization are separate.
ID-token bytes and principals are excluded from diagnostics; input strings and
ordinary C++ copies have normal lifetimes, without a complete memory-erasure claim.

## Qualification and remaining admission

Build the optional slice without the desktop/runtime dependency build:

```sh
cmake -S native/security -B build/security -DCMAKE_BUILD_TYPE=Release -DLUI_BUILD_OIDC_VERIFIER=ON
cmake --build build/security --parallel 2
ctest --test-dir build/security --verbose --output-junit Qualification.xml
```

The focused CI runs Release and ASan/UBSan, including all original session tests.
Tests generate disposable RSA keys in memory and use only `.invalid` synthetic
issuers; no signing secret is printed or retained. They cover signatures, key/
algorithm substitution, issuer/client/nonce, exact binding, single use, concurrency,
claim types, date boundaries, duplicate JSON, clocks, profile rollover, capacity,
abandonment and session composition. Actual source/dependency/result hashes and
failed attempts belong with the final qualification receipt.

CAD consumption remains blocked on a reviewed immutable runtime bridge/SDK,
maintained complete flow and verified principal intake, actual device/channel and
time-health evidence, revocation delivery, protected token consumers and actual
fresh byte-admission disclosure. A pass here permits none of those claims. CAD
keeps account linkage, agency permissions, independent CJIS eligibility and all
disclosure/audit decisions. Agencies maintain authoritative personnel approvals
and supported configuration; software must still enforce the accepted evidence.

The packaging campaign has been notified of the new public-key consumer. Both
use maintained OpenSSL EVP; algorithm/trust requirements differ, and no shared key
store or parser framework has been invented. Publisher trust never becomes user
identity. V7, CAD ledgers and the active endurance/presentation fixtures are untouched.

References: [jwt-cpp release](https://github.com/Thalhammer/jwt-cpp/releases/tag/v0.7.3),
[OIDC ID-token validation](https://openid.net/specs/openid-connect-core-1_0.html#IDTokenValidation),
[OAuth security BCP](https://www.rfc-editor.org/rfc/rfc9700.html).
