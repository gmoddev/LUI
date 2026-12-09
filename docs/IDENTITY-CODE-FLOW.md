# IS-02B managed-host code-flow composition

Development, optional managed desktop-host profile. This assembly is not installed
into WinUI/GTK, exposed to Luau, or packaged as an admitted SDK capability. It adds
no CLR requirement to the native CAD authority. Its qualification uses an in-memory
synthetic provider and the actual [IS-02A native verifier](OIDC-EVIDENCE.md) through
a **test-only** owned process oracle. That oracle is not a production IPC/authentication
protocol, listener or alternate server implementation.

Actual source-matched results: [IS-02B qualification](IDENTITY-CODE-FLOW-QUALIFICATION.md).

## Inspected options and selected boundary

| Inspected option | Decision for this slice |
| --- | --- |
| liboauth2 2.4.0 | Maintained C option, Apache-2.0. Its documented high-level relying-party flow owns cookie-based state/sessions and brings curl, Jansson and cjose alongside OpenSSL. Do not import that parallel stack solely for this small existing desktop-host consumer. Native authority adoption remains a separate decision; no claim that the library is generally unsuitable. |
| iddawc | Upstream explicitly marks the project closed/archived. Do not adopt it as the maintained identity implementation. |
| AppAuth | Maintained platform clients are documented for Android, Apple platforms and JavaScript. Those are future platform candidates, not this Windows managed-host integration. |
| Duende.IdentityModel.OidcClient 7.1.1 | Selected for the existing .NET desktop-host family. Apache-2.0, maintained manual code-flow APIs. Reuses the runtime already required by WinUI; no managed authentication server/service is added. |

Source references: [liboauth2 API](https://github.com/OpenIDC/liboauth2),
[iddawc status](https://github.com/babelouest/iddawc), [AppAuth platforms](https://appauth.io/),
[Duende manual mode](https://docs.duendesoftware.com/identitymodel-oidcclient/manual/).
These findings informed this declared profile; they are not an exhaustive rejection
of every native library or permission to introduce another runtime into CAD.

The exact package is repository revision `ab00474eb5311c3b4431b992e7296e779f5904aa`.
Its measured raw NuGet archive SHA-256 is
`47cac9437a7e533a497e3b644328d995962221f1b02381c2a94cd27814435ff0`.
The committed lock files pin its four-package closure and NuGet package-content
hashes. Those restore hashes and separately measured raw-archive hashes are distinct
records; do not silently equate hash schemes. Locked restore uses the explicit
nuget.org source mapping. No agency credentials/feed were used.

| Resolved package | License |
| --- | --- |
| Duende.IdentityModel.OidcClient 7.1.1 | Apache-2.0 |
| Duende.IdentityModel 8.1.0 | Apache-2.0 |
| Microsoft.Extensions.Logging.Abstractions 10.0.13 | MIT |
| Microsoft.Extensions.DependencyInjection.Abstractions 10.0.13 | MIT |

Notices are carried into the optional assembly's output. No CAD public license,
commercial arrangement or operational approval is established by dependency use.
The library's own certification claims do not certify this integration.

## Small host API and ownership

`CodeFlowAttempt.BeginAsync` captures an immutable provider profile and recipient
binding, a required trusted identity exchange and an explicit TimeProvider. It
returns an authorization URL; **it never opens a browser or listener**. Profile
construction/selection is trusted host administration, not callback input.

The host must supply an already approved `ITrustedIdentityExchange` implementation
whose nonce is immutable, whose verifier enforces issuer/client/key/time/binding
and one-time completion, and whose disposal cancels/drains bounded work. The
interface is not a trust proof and cannot be registered by ordinary plugins or
accepted from serialized client claims. No accepting default verifier is provided.
Qualification uses the actual native C++ verifier, not a fabricated Verified flag.
A reviewed public runtime bridge/SDK for that interface is still absent.

Begin transfers ownership on entry, including failure. The attempt owns the
exchange and its HTTP handler/clients. `CompleteAsync` consumes the attempt on its
first call, including wrong state/callback/binding/cancellation. Concurrent callers
have one redemption winner; no completion retry occurs. `DisposeAsync` cancels,
awaits the same drain for concurrent disposers and releases owned references.
After retirement it returns no authorization URL; state/PKCE references are
dropped. Immutable strings, HttpClient/library copies and returned evidence have
ordinary independent lifetimes; complete memory erasure is not claimed. This is
transient protocol state, not refresh-token/password/key custody.

Completion returns only typed disposition and the trusted verifier's minimal
identity evidence. It returns no library ClaimsPrincipal, access token or refresh
token. Even if the maintained library returns success without an ID token, the
wrapper requires successful independent verification. A result has no CAD grants,
agency linkage, eligibility, purpose, device attestation or disclosure authority.
A workstation cannot send this record or a Boolean and become server-authorized.
The local native-verifier fixture is not a standard or approved mechanism for
forwarding desktop ID tokens to a CAD server. No proprietary token-exchange
protocol is proposed. The authoritative server still needs its own reviewed
standards-based relying-party/API-token profile and verified transport/intake.

## Enforced profile and truthful failures

- Pinned issuer/client/revision and static approved HTTPS authorization/token
  endpoints; no discovery, PAR, userinfo, refresh, endpoint inference or key retry.
  TLS verification uses the normal managed stack; there is no verification-disable
  callback. Production HTTP redirects and cookies are disabled.
- Public-client authorization code flow, openid scope, maintained state generation
  and PKCE S256. The native exchange's nonce and requested maximum authentication
  age are included through the maintained client; no client secret is required.
- One exact registered literal-loopback HTTP redirect with explicit nondefault
  port and captured path. It accepts a full callback URL, not a route selected by
  the callback. Wrong origin/port/path, fragments, duplicate security parameters,
  mismatched optional response issuer and wrong recipient binding refuse before
  disclosing a code/PKCE verifier to the token endpoint. Redirect data remains
  untrusted until maintained state validation and native token verification.
- Only bounded POST form requests to the captured token endpoint; request/response
  budget 32 KiB, callback/authorization URL 8 KiB, backchannel timeout 10 seconds.
  Redirection, malformed/non-JSON/oversized replies cannot produce evidence.
- Identity signatures are mandatory through the required verifier. The maintained
  client's unsigned/no-validation fallback is not exposed. Its raw-response/error
  tracing is forced off with NullLoggerFactory; callers receive fixed outcomes,
  not raw provider descriptions or callback/token payloads.
- Local attempt duration is at most 120 seconds and profile expiry is checked
  before/after awaits. The native verifier independently checks its fresh UTC and
  suspend-inclusive lifetime. The managed TimeProvider is a required host input,
  not proof of deployment time health or a replacement for native enforcement.

Cancellation before any request is Canceled. Cancellation/I/O loss after the
request may have been issued is Unknown; the code might have been redeemed. Never
retry that attempt. Start a new approved login, without claiming the prior code
was consumed or not consumed. The fixture tests this classification with controlled
handler failures; it does not prove an actual IdP lost-response recovery protocol.
Denial always withholds evidence. Identity verification creates no CAD mutation.

All HTTP and verifier implementations are trusted host dependencies that must
honor finite cancellation/retirement contracts. This component cannot forcibly
contain arbitrary in-process code. Browser work, account selection, active-human
confirmation, shared-workstation switching and UI focus/cancellation ownership
require their own host qualification. No silent SSO or Microsoft/Google/FIDO/
Samsung device behavior is claimed by this synthetic profile.

## Reproduction and exact remaining boundaries

The focused workflow builds the native oracle, uses the repository-pinned .NET SDK
10.0.402, locked restore and a test-only pinned .NET 10.0.16 runtime with roll-forward
disabled. Run from the repository with those declared development prerequisites:

```sh
cmake -S native/security -B build/security -DLUI_BUILD_OIDC_VERIFIER=ON -DLUI_BUILD_IDENTITY_FLOW_ORACLE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/security --parallel 2
ctest --test-dir build/security --verbose
dotnet restore tests/identity-managed/Identity.Tests.csproj --locked-mode --configfile backends/managed/Identity/NuGet.Config
dotnet run --no-restore --project tests/identity-managed/Identity.Tests.csproj --configuration Release -- "$PWD/build/security/LuiOidcFlowOracle" "$PWD/build/security/ManagedQualification.json"
```

The test console uses .NET on Linux for protocol composition. That does not
establish native Windows/browser behavior, GTK hosting, deployment or operational
authentication. ASan/UBSan apply to the native fixtures/oracle; the managed assembly
runs Release in both cohorts. No performance claim is inferred from test duration.

Before CAD consumes any path, review an immutable runtime bridge and successor SDK
with approved producer/consumer identities. Qualify real browser/callback/channel
ownership, exact IdP registration and metadata/key rotation/outages, trusted time
health, device and assurance evidence, revocation and protected token custody.
The native authoritative server's complete flow/client profile remains unresolved;
this desktop component must not silently add CLR to it. A client-verified record
never substitutes for authoritative server verification and account admission.

Then use CAD's existing internal read/note slice for current agency/eligibility/
policy checks and durable access auditing. Actual byte-admission disclosure and
invalidation remain independent gates. Agency officials maintain personnel records
and approved configuration; LUI supplies correct generic verification/lifetime
mechanisms, CAD enforces public-safety authorization, and deployment owners qualify
actual identities, roots, time, encryption and recovery. No certification scheduler
or new personnel system is introduced. V7, CAD ledgers, all unresolved findings and
the active endurance/presentation fixtures are unchanged.
