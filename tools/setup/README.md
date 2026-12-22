# LUI Setup Preview.6c for Windows x64

The Preview.6c installer offers Direct2D, Shared WinUI and Portable. Each edition includes the updated project checker and VS Code extension. All three SDK archives come from the Preview.6c release.

Run `LUI-Setup-Preview.6c-x64.exe`. Setup suggests a versioned folder inside `%LOCALAPPDATA%\LUI\SDKs`. Change the parent directory with **Change folder** or start the wizard with `--directory <parent>`. The wizard asks before installing. Existing directories are preserved.

| Edition | Runtime requirements |
| --- | --- |
| Direct2D | .NET 10 x64 for the CLI and preview. The native desktop app supports a subset of controls and uses source projects. |
| Shared WinUI | .NET 10 x64 and Windows App Runtime 1.8 x64 (8000.946.1701.0 or newer). Recipients of shared WinUI apps need these too. |
| Portable | Includes the WinUI host and both runtimes. |

Both smaller editions include the native Direct2D host. The Shared edition defaults to WinUI. Portable includes the same CLI with its .NET runtime. In a compact SDK folder, try

```powershell
.\lui.cmd doctor
.\lui.cmd new Hello
.\lui.cmd run Hello\lui.json --backend direct2d
.\lui.cmd build Hello\lui.json --backend direct2d --output Dist
```

With Shared you can also select `--backend winui`. Use WinUI for compiled desktop packages. The two compact editions have their own manifest digests. Keep older SDKs for projects that pin them. To remove an edition, move any projects you saved there out first, then remove just its versioned folder.

## Downloads and trust

This is an unsigned preview. Keep Windows protections enabled and verify the setup executable against a trusted release checksum. The installer checks for an exact ZIP filename beside the executable before attempting GitHub. To install offline, keep the matching archive next to setup and install any prerequisites first. Windows supplies curl.exe and tar.exe on supported recent Windows versions.

Setup checks archive length and the SHA-256 compiled into the executable before extraction. It runs `lui doctor` on the staged SDK before renaming it into place. The final page offers an optional link to [Gargantuan](https://github.com/gmoddev/gargantuan). Setup leaves PATH, machine settings, shared runtimes and editor configuration alone.

## Building a release on a Windows worker

Use Rust 1.98.0 with the x64 MSVC target, the Windows SDK and the repository's pinned .NET SDK. Keep the working and output directories separate and start with fresh directories. From the repository root on the worker run

```powershell
python scripts/Build-SetupProfiles.py --archive LUI-0.1.0-preview.6c-WindowsX64.zip --work build/SharedInput --output build/Setup --sdk-version 0.1.0-preview.6c --sha256 <portable-archive-sha256>
```

The builder checks the portable archive digest before reusing its native components. Check the new ZIP lengths and SHA-256 hashes against `Profile::size` and `Profile::digest` in `src/install.rs`. A new release build can change these values. Update the pins after reviewing the archives and before building the installer.

```powershell
$env:RUSTFLAGS = '-C target-feature=+crt-static'
cargo test --locked --release -j 3 --manifest-path tools/setup/Cargo.toml
cargo build --locked --release -j 3 --manifest-path tools/setup/Cargo.toml
```

Set `LUI_SETUP_OFFLINE_TEST` to the directory containing all three ZIPs to check local installation. Set `LUI_SETUP_NETWORK_TEST` to a fresh absolute local parent directory to include the live portable download test. For an end-to-end test, put the three ZIPs alongside setup and run `python tests/project/SetupWindows.py <absolute-setup-exe> <fresh-output-directory>` in a logged-in test account with both shared runtimes. The test uses a never-switched desktop, drives only the setup process, and launches a self-closing project from each SDK and its distribution. It leaves output for inspection.
