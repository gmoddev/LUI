# Compiled applications

## Package and recipient contract

The original portable `.lpac` version 1 contract is preserved. Release modules
use the existing pinned Luau compiler at O2/D0, with logical module identities,
lazy evaluation, import ownership, cache and cycle rules unchanged. Declared
metadata/resources and source hashes accompany bytecode; source bodies do not.
The runtime captures one bounded immutable standard ZIP and does not unpack it
into a source tree. Existing source preparation, O1/D2 development, source
staging, inspection and preview remain available.

Version 2 adds native images to that same contract. It requires the producer to
select `WindowsX64` or `LinuxX64` explicitly and provide an already resolved
single-platform manifest. It does not resolve dependencies or infer a target.
Every image's path, length, SHA-256, declaration, provider identity/version and
capability requirements are covered by the signed index. Foreign-platform
packages can be built/signed as data, but execution refuses a mismatched target.
The existing captured-image native loader verifies its ABI/identity and actual
registrations. Windows uses its anchored temporary-image procedure and bounded
DLL search; Linux uses the existing sealed memfd loader. Archive files are not
extracted as arbitrary native dependency trees.

Native trust is separate from publisher authentication. A desktop operator must
opt in with `--allow-native true`; headless execution retains its existing named
SDK provider allowlist and exact image pins (`--providers Crypto`, for example).
The archive cannot grant capabilities or confer native trust. Native machine
code is privileged process code. This is not a native sandbox. Images must work
with the qualified host/system dependency set; arbitrary private transitive
DLL/ELF dependency resolution is outside this first contract.

An optional `.ldbg` is a separate deterministic standard ZIP containing declared
source bodies and O2/D2 debug bytecode. It binds both the exact raw `.lpac`
SHA-256 and canonical index digest, the compiler revision, module identities and
original authenticated source hashes. Verification reconstructs the same
captured source contract and recompiles with the existing compiler before
comparing debug artifacts. Even a repacked byte-equivalent application index
needs its own matching sidecar when raw archive bytes change. Release execution
never reads the sidecar and cannot replace release code with it. A sidecar is
developer evidence, not a runtime debugger/attach protocol. Keep it private when
source disclosure is unwanted. Host PDBs are omitted from ordinary recipients;
this sidecar does not claim to supply native DLL or .NET symbols.

Publisher signatures are detached 64-byte Ed25519 signatures produced and
verified through the existing OpenSSL EVP provider. The domain remains
`LUI-LPAC-V1\n`; the index itself contains the format version. Each covered member
is checked before admission. Execution also enforces the exact Luau revision,
bytecode version, compile profile and runtime contract. Unsigned inspection is
explicitly unverified and never executes. Public-key PEM input accepts one
Ed25519 public block; signing accepts one unencrypted PKCS#8 Ed25519 private
block. Both reject non-whitespace trailing material, wrong types and password
prompts. Signing keys are producer-owned external files; no key is generated or
copied into an application distribution. No hardware/OS key custody, encrypted
key UI, revocation service, freshness/rollback policy or key rotation service is
claimed. Publisher identity remains separate from operator/session identity.

`build <app.lpac> --mode project|headless` stages a new application directory
using the existing SDK host inventory and a temporary incoming directory. It
copies the signed archive, detached signature and explicit external publisher
policy into `Application`, then publishes the completed directory. The
bootstrap host and its publisher policy must arrive through an authenticated
distribution channel: replacing the host and public key together is outside
package authenticity. The public key is not self-authenticating. Protect this
bootstrap with the distributor's established platform signing/installation and
filesystem policy. No marketplace, updater, DRM or second build system exists.

Windows recipients carry the selected host, self-contained .NET/WinUI files
when desktop presentation is selected, exact pinned C++ runtime and notices.
The headless profile excludes CLR and presentation dependencies. Recipients do
not need CMake, Visual Studio, the .NET SDK, the CLI, the checker, the project
packager or application source. The shared native runtime still contains its
existing compiler to preserve source workflows; this does not require an
installed source-build toolchain.

Linux recipients use the existing installed GTK/headless host layout and
self-contained managed CLI/preview for SDK developers. GTK/OpenSSL and their
distribution system dependencies remain explicit prerequisites. This first
profile is not an AppImage, static universal Linux binary or a qualification of
every Linux distribution. Portable version 1 bytecode remains usable across
qualified Windows/Linux hosts with the same pinned contract; native version 2
artifacts are per-platform.

## Developer workflow

Use a qualified extracted SDK with its exact `SdkManifest.json` and retain the
project's `LuiToolchain.json` pin. The source-based path stays `new`, `check`,
`preview`, `run`, `stage` and directory `build`. Packaging is an opt-in final
step, using the existing CLI and native project tool:

```powershell
lui doctor --sdk C:\LuiSdk
lui check .\lui.json --sdk C:\LuiSdk
lui build .\lui.json --sdk C:\LuiSdk --format lpac --identity Example.App --version 1.0.0 --output .\App.lpac --debug-output .\App.ldbg
lui sign .\App.lpac --sdk C:\LuiSdk --key C:\PublisherKeys\Private.pem --output .\App.lpac.sig
lui verify .\App.lpac --sdk C:\LuiSdk --signature .\App.lpac.sig --publisher-key C:\PublisherPolicy\Publisher.pem --debug .\App.ldbg
lui build .\App.lpac --sdk C:\LuiSdk --mode project --signature .\App.lpac.sig --publisher-key C:\PublisherPolicy\Publisher.pem --output .\Distribution
```

For native declarations, add `--target WindowsX64` or `--target LinuxX64` to the
first build after the existing package workflow resolves that platform. Desktop
distribution/run needs the separate `--allow-native true` opt-in; headless
distribution/run takes `--providers` with the supported SDK provider names.
Self-contained recipients launch `Start-LUI.cmd` or `Start-LUI.sh`, without the
producer CLI. Headless arguments such as `--stdio` remain the existing host
arguments. Distribute the entire selected host directory, not just the archive.
Alternatively, distribute `.lpac` plus signature to an already qualified,
trusted installed host. Source directory distributions remain supported.

Outputs must be new paths. Debug generation is a separate operation: if the
optional sidecar step fails after the release archive is written, retain the
archive and failure evidence and choose fresh output paths for the retry. There
is no silent overwrite. `verify --debug` first verifies release publisher trust,
then sidecar matching; direct internal debug matching alone is not publisher
authentication.
