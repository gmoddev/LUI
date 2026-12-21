# Compiled application packaging

## Implemented v1 contract

An `.lpac` is a standard ZIP with stored regular members, portable case-sensitive
paths, bounded entry count and no archive extraction. The builder sorts member
names, omits timestamps, and writes exclusively to a new output. The release
profile compiles each module independently with pinned Luau optimization 2,
debug 0, type information 0 and coverage 0. Ordinary source preparation retains
its existing optimization 1/debug 2 behavior.

`LuiApplication.json` is canonical UTF-8 JSON (nlohmann JSON sorted-object dump,
no whitespace), with duplicate keys and nesting beyond 16 rejected:

| Field | Meaning |
| --- | --- |
| Format / Version | `LUI-LPAC` / integer `1` |
| Identity / ApplicationVersion | Portable identity up to 64 bytes; numeric `major.minor.patch` up to 32 bytes |
| RuntimeContract | `LuiProjectV1`, implemented by this candidate's application admission API |
| LuauRevision / BytecodeVersion | Exact pinned compiler/runtime revision and compiler target bytecode version |
| Descriptor | Existing canonical compiled project descriptor, including manifest, lock, original source identities, declaration hashes, compile profile and artifact hashes |
| Modules | Logical ID, original staged source path/hash, `.luauc` member name, SHA-256 and byte length |
| Files | Exact metadata/resource path, role, SHA-256 and byte length |

Compiled members are `Modules/<SHA256(logical ID)>.luauc`. They contain ordinary
Luau bytecode, not standard Lua bytecode, a new instruction set or a confidential
format. `.luac` was rejected as ambiguous. Compatibility and format identity live
in the authenticated outer index; raw standalone `.luauc` files are not an
admitted distribution/execution format. Logical IDs and `require` paths remain
the existing `.luau` identities, including dependency ownership/lock rules.

The original source bytes are omitted. The native reader validates the signed
index and all member hashes, then reconstructs the existing bounded project
descriptor through its manifest/lock validators using authenticated original
source hashes. It checks exact descriptor equality and admits immutable bytecode
to the existing module snapshot. It performs no source parsing/compilation or
loose-module fallback at runtime. Existing VM module caching, lazy evaluation,
initialization-effect checks, import-depth limits and cycle handling are reused.
Bytecode bytes are captured up front; VM module loading/evaluation stays lazy.

Resources stay in immutable archive bytes and are copied on explicit resource
reads. All resources are hashed at admission, without decompression. Existing
desktop image bridges still capture declared image assets under their existing
budgets; v1 does not claim a new lazy desktop image decoder. ZIP compression,
memory mapping, streaming signatures, lazy bytecode storage and executable
native/provider members are not implemented. Their added complexity needs
measured justification. There is no startup extraction directory.

Admission limits: archive 96 MiB, index 1 MiB, 1,536 entries, 256 modules,
16 MiB/member, 64 MiB total bytecode and 64 MiB other content, with the existing
128 MiB conservative retained-data budget. ZIP parser allocations are separately
capped at 8 MiB per reader before parsing the directory. Existing manifest/lock,
declaration, module graph and portable-path limits still apply. These are input
and retained-data budgets, not a claim that transient allocations or process RSS
are limited to 128 MiB. ZIP headers are checked by miniz; encrypted, compressed,
nonregular, duplicate/case-colliding and unsafe-path members are rejected.

## Publisher trust, permissions and key custody

The detached `.lpac.sig` is exactly 64 Ed25519 signature bytes over
`ASCII("LUI-LPAC-V1\n") || exact canonical index bytes`. Index coverage includes
identity/version, runtime/compiler requirements, the full existing project
descriptor and every executable/resource member's name, length and SHA-256.
Archive layout/timestamps are not signature claims. Every covered member is
checked before a project handle reaches the VM. Structural ZIP/JSON parsing and
bounded compatibility checks occur before signature verification; they never
execute bytecode. Inspection is data-only and explicitly reports `Unverified`.

The operator supplies an external trusted Ed25519 public PEM and a detached
signature. No key embedded in the package, adjacent-key auto-discovery, trust on
first use, online registry or implicit unsigned execution is supported. The host
must authorize the key as a **compiler publisher**: Luau does not promise safety
for arbitrary hand-crafted bytecode. A valid publisher signature is not a
bytecode safety proof. The C++ `ApplicationTrust` also supports exact identity
and version policy; the CLI reports identity/version for deployment checks.
There is no automatic downgrade/rollback prevention, revocation or key rotation
service in v1. Host owners must define those policies externally.

OpenSSL's existing EVP provider implements SHA-256 and Ed25519; miniz 3.1.2 is
hash-pinned in the existing dependency manifest and its MIT notice is carried by
native/SDK staging. The packaging branch owns archive admission, publisher
verification and the additive internal host APIs. It does not change the Crypto
provider's public surface, credential resolver or service/session identity.
Publisher-key custody can later consume protected-key facilities without
equating a package publisher with an application user or session identity.

Signing is an explicit offline build operation with an external private PEM.
The helper does not prompt for passwords and does not support encrypted PEM,
hardware-key services or production key provisioning. Protect signing material
outside source/staging/output trees; apply deployment-specific key protection.
Test evidence uses generated disposable keys only. Authenticity does not provide
confidentiality, runtime permissions, deployment isolation, operational approval
or regulatory compliance. Metadata cannot grant host capabilities; a signed
network-capability fixture is refused by a host granting no capabilities.

## Developer workflow

No additional application build manifest or build system is needed. Restore
dependencies with the existing `lui package restore` workflow, selecting the
recipient's platform/profile and explicit modules; use its resulting `lui.json`.
Use a separate manifest/output for desktop, headless and shared content. Only
declared modules, metadata and assets are included, never a recursive directory
scan. Server implementation and credentials must not be declared in a desktop
manifest. Packaging cannot infer a module's confidentiality or application role.
The focused test checks exclusion of undeclared server-code and secret canaries.

Using this candidate's matched CLI, project tool and hosts:

```text
lui build lui.json --format lpac --identity example.app --version 1.0.0 --output App.lpac --project-tool <tool>
lui inspect App.lpac --project-tool <tool>
lui sign App.lpac --key <protected-private.pem> --output App.lpac.sig --project-tool <tool>
lui verify App.lpac --signature App.lpac.sig --publisher-key <trusted-publisher.pem> --project-tool <tool>
lui run App.lpac --mode headless --host <host> --signature App.lpac.sig --publisher-key <trusted-publisher.pem>
lui run App.lpac --mode project --host <native-host> --signature App.lpac.sig --publisher-key <trusted-publisher.pem>
```

Use `--sdk` only with a newly assembled matched candidate SDK; the resolver keeps
its existing component and project-pin checks. Existing published/frozen SDKs do
not acquire these commands by reading newer documentation. `stage` and directory
`verify` retain their existing source-based contracts, and `.luipkg` remains the
separate reusable-library distribution format. V1 `.lpac` refuses native provider
dependencies instead of broadening the existing trusted-native authority model.
This initially limits CAD qualification to its pure domain/protocol workload,
not PostgreSQL/Operations provider integration.

Direct host/tool equivalents are `LuiProjectTool --compile <manifest> <output>
<identity> <version>`, `--inspect-application`, `--sign-application`, and
`--verify-application`; the headless/GTK/WinUI hosts accept `--package`,
`--signature` and `--publisher-key`. The native host interface adds
`Lui_ApplicationPrepareV1` and `Lui_ProjectCopyResourceV1`; existing project and
stable extension ABI layouts are unchanged. No reflection/SDK Luau contract bump
or independent native-provider allowlist was introduced.

Development uses existing source-based checking/debugging. Release bytecode has
debug information stripped. Keep original source and its hashes/build inputs in
protected build records for diagnosis. Separately packaged debug symbols/source
and post-strip line restoration are assessed but not implemented. Compiled
errors retain existing bounded diagnostic behavior; stripped code cannot promise
source lines or local-variable information. No new foreground error surface or
interactive helper was added.
