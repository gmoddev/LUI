# Build and run

This guide is for framework contributors building from source. Application
authors can use the [published preview SDK workflow](SDK.md) without these build
tools. The download is unsigned and experimental; general clean-machine support,
ordinary downloaded-file trust and signing remain open.

Clone the public source from `https://github.com/gmoddev/LUI.git`. Run commands from its root. Dependency fetching happens during build preparation; application evaluation never fetches undeclared modules or assets.

## Windows x64

Requirements: Visual Studio 2022 or 2026 with C++ and CMake components, Windows SDK 10.0.26100, .NET SDK 10.0.402, Python 3.12+, Node.js 24.22.1 and Perl for the pinned static OpenSSL build. Use PowerShell 7. The script discovers Visual Studio's CMake and builds managed projects with the separately installed dotnet CLI.

```powershell
./scripts/Build-Windows.ps1
```

Launch the hello example from the managed host output (the platform-specific output layout can vary with MSBuild settings):

```powershell
./backends/winui3/bin/x64/Debug/net10.0-windows10.0.19041.0/win-x64/Lui.WinUI.exe examples/hello.luau
```

The native runtime DLL is copied into the host output by its project. A schema v2 application can be launched with `--project examples/modular/lui.json` instead of a script path.

For a self-contained modular application folder:

```powershell
./scripts/Publish-Windows.ps1 -ManifestPath examples/modular/lui.json -Mode project -OutputDirectory build/package/modular -CppRuntimeDirectory '<VisualStudio>/VC/Redist/MSVC/14.44.35112/x64/Microsoft.VC143.CRT'
```

Supply the release x64 CRT directory from the licensed Visual Studio installation;
its bytes must match cmake/WindowsCppRuntime.json. The package includes those
runtime DLLs and their Microsoft notices beside the executable.
Run `Start-LUI.cmd` in the resulting folder. Select a fresh output path for each staging operation.

WinUI construction commands that override the output directory must retain its
terminal directory separator (for example `-o ./WinUI/`). The supported publish
scripts normalize that path and inspect the generated application PRI for
`App.xbf` and the self-contained WinUI theme resources. This is a source-packaging
check using the Windows SDK's existing MakePri tool; it adds no SDK execution
prerequisite. A successful compiler exit alone does not verify that resource
index. See the [retained resource correction](NATIVE-WINUI-RESOURCE-CLOSURE.md).

## Linux headless

Requirements: CMake 3.24+, a C++17 compiler, Git, OpenSSL 3 development files, .NET 10 and Node.js 24 for managed/editor tests. Python 3.12+ is used by qualification scripts and selected fixtures. Install the exact SDK/Node versions in global.json and .node-version; qualification rejects other versions.

```sh
cmake -S . -B build/linux-x64 -DCMAKE_BUILD_TYPE=Debug
cmake --build build/linux-x64 --parallel 2 --target LuiNativeQualification
ctest --test-dir build/linux-x64 --output-on-failure
```

## Linux GTK4

Install GTK 4.10+ development files and pkg-config in addition to the headless requirements. See the [GTK host guide](../backends/gtk4/README.md) for launch and packaging. Native CI uses Xvfb, a private D-Bus session and AT-SPI tooling.

```sh
cmake -S . -B build/gtk4 -DCMAKE_BUILD_TYPE=Debug -DLUI_BUILD_GTK4=ON
cmake --build build/gtk4 --parallel 2 --target LuiGtkQualification
ctest --test-dir build/gtk4 -R '^LuiGtkTests$' --output-on-failure
```

For the full Linux headless/tooling gate, run `bash scripts/Qualify-Linux.sh`; it includes the pinned Rust fixture. For native GTK mapping, scales 1/2, live AT-SPI and relocated package gates, install Xvfb/D-Bus/AT-SPI test dependencies and run `bash scripts/Qualify-Gtk.sh`. Both accept a build directory followed by extra CMake configure arguments to reuse dependency caches. Windows full qualification uses `./scripts/Build-Windows.ps1 -NativeServiceProof`.

## Dependencies and generated files

[Dependencies.json](../cmake/Dependencies.json) pins Luau, Asio, JSON and the Windows OpenSSL source. [global.json](../global.json) and [.node-version](../.node-version) select SDK 10.0.402 and Node 24.22.1 for qualification. [TLS-DEPENDENCY.md](TLS-DEPENDENCY.md) records the OpenSSL provider profile. An existing Luau checkout can be supplied with `-DLUAU_SOURCE_DIR=<directory>`; Windows build scripts require the pinned revision. Preserve incremental dependency caches.

On Windows, `scripts/Generate-Types.ps1 -SchemaDump <LuiSchemaDump.exe> -Root .` regenerates [API.md](API.md), [types](../types/LUI.d.luau) and [schema](../types/schema.json). Build scripts/CI check generated consistency. Include the MIT and third-party notices in distributed folders.

See [testing](TESTING.md), [platform support](PLATFORMS.md) and the [modular example](../examples/modular/README.md) for CLI/editor commands and scope limits.

## Owned native service proof

Install Rust 1.98.0 through rustup as pinned in rust-toolchain.toml, then configure with
`-DLUI_BUILD_RUST_PROOF=ON`. `LuiRustProof` builds the crate in debug and release
with locked offline inputs and two Cargo jobs. `LuiNativeRuntimeTests` and
`LuiOwnedProjectTests` depend on that target. CTest runs interoperability,
captured-project and isolated quarantine cases. Windows's full script enables
this with `-NativeServiceProof`. No crate downloads are required.

## Optional service/PostgreSQL host

The ordinary headless target includes the opt-in service lifecycle and has no
libpq dependency. Enable `LUI_POSTGRESQL=ON` only for its PostgreSQL host flavor;
CMake uses `find_package(PostgreSQL 17 REQUIRED)`. To reproduce development
qualification use the exact libpq 18.7 artifacts in
`native/postgresql/Dependencies.json`, then set PostgreSQL_INCLUDE_DIR and
PostgreSQL_LIBRARY_RELEASE (or the supported PostgreSQL_ROOT) to that private
tree. No installer or machine-wide PATH change is required. On Windows,
`LUI_POSTGRESQL_RUNTIME_DIRECTORY` names the extracted, trusted upstream DLL
directory copied beside the host. Record and qualify its transitive DLLs.

An existing Windows static OpenSSL install tree can be reused through
`LUI_OPENSSL_INSTALL_ROOT`. Its header version and both libraries must match
the repository pin; retain binary hashes and compiler/CRT provenance in the
qualification record. This is a private dependency cache, not a global install.

`Package-ServiceMilestone.py` stages a new source-pinned native capability
bundle using existing catalogs/hashing. It is separate from the full desktop
SDK manifest/CLI entry gate and requires exact-byte clean-recipient evidence.
See [Service runtime](SERVICE-RUNTIME.md) and [implementation/admission state](INFRASTRUCTURE-IMPLEMENTATION.md).

## Experimental browser profile

The [browser host guide](../backends/browser/README.md) describes captured
native-free applications, Release WASM builds, deployment/CSP, limits and the
pinned Chromium/Firefox/WebKit test profile. After selecting the pinned Emscripten
SDK, Node and Playwright installations, run:

```sh
bash scripts/Qualify-Browser.sh build/browser build/browser-tools-native
```

Foreground keyboard/pointer and selected real IME/Orca sessions need the isolated
display/D-Bus/software environment documented in the host guide. Runtime native
services, HTTP and multiple windows remain unsupported. This experimental
profile does not qualify Safari/mobile or general screen-reader usability.
