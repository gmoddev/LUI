# TLS dependency and build

LUI's private TLS provider uses OpenSSL via Asio. The provider is implementation detail; ordinary Luau exposes HTTPS calls and hosted HTTP's Boolean `TLS` option.

## Windows

Use the Visual Studio MSVC x64 CMake generator and Perl on PATH. The build downloads upstream OpenSSL 3.5.9 with SHA-256 `603f5602e2eef00d77fbd429d34dcd5822bb301757a1bc9cdb24c670f1eb859a` from release commit `45e844fa2a14ec92d146bd8f5778ac130b6625fb`. No machine installation or OpenSSL DLL is required. Compression, loadable modules, the legacy provider, vendor tests and vendor documentation remain disabled. Library builds use OpenSSL's standard CRT-neutral static configuration.

The default `-DLUI_OPENSSL_ASM=AUTO` uses OpenSSL's CPU dispatch when CMake finds NASM 2.09 or newer. The assembler is only a build dependency. Use `ON` to require acceleration in a release build or `OFF` to force the portable implementation. The configure log reports `enable-asm` or `no-asm`. The two profiles have separate caches under `<build>/_deps/lui-openssl-asm` and `<build>/_deps/lui-openssl`. Certificate checks, trust policy and allowed TLS versions are identical.

The native build preserves this cache across incremental builds and Debug/Release consumers of the same compiler/architecture tree. OpenSSL's NMake build is serial; the surrounding CMake build uses its selected job bound. Source, build scripts, and archive hash changes trigger the relevant steps. Logs are inside the dependency's stamp directory. Native build output and the WinUI host build/publish folder carry `THIRD-PARTY-LICENSES/OpenSSL.txt`.

## Linux

CMake requires the distribution's OpenSSL 3 development package (`libssl-dev` on Ubuntu). The distribution owns security updates; LUI links its OpenSSL libraries and uses its default trust paths. This does not install a Linux UI backend. Windows CI checks the pinned static provider; Linux CI checks the distribution provider with the same tests.

## Trust and credentials

See the [application contract](SPEC.md#networking) for the runtime boundary. `Lui_SetTlsOptions` consumes explicit in-memory host data; neither ordinary Luau nor the current manifest loads private keys. Test bundles are public synthetic fixtures and never modify OS certificate stores.

## Maintenance

Track upstream OpenSSL 3.5 LTS security releases and update the Windows URL, hash, commit record, and build cache namespace together. Requalify Windows/Linux tests after a provider update. Retain the Apache 2.0 notice in distributed runtime packages. Linux security maintenance follows the selected supported distribution.
