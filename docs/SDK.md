# LUI SDK and VS Code

Build a native desktop app or a headless tool in Luau. The current release is [Preview 6c](https://github.com/gmoddev/LUI/releases/tag/sdk-v0.1.0-preview.6c). The [documentation website](https://gmoddev.github.io/LUI/) includes working projects, the API reference and a version selector.

## Choose an SDK

[Install and verify your download](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/install/). These previews are unsigned. Keep system protections enabled and compare the SHA-256 for the exact asset before installing.

- **Windows x64** — choose Portable for a first app. Shared WinUI uses installed runtimes. The Direct2D edition targets a [smaller set of controls](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/direct2d/) and source projects.
- **Linux x64** — extract the archive with executable permissions intact. Desktop applications need GTK 4.10 or newer. [Headless tools](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/headless/) can run without a display.

Run `.\lui.cmd doctor` on Windows or `./lui doctor` on Linux from the SDK directory. A successful result checks the integrity of this installation. Keep existing SDKs when [upgrading a project](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/workflow/). Both the version and the manifest hash in `LuiToolchain.json` must match the selected SDK edition.

## VS Code

1. Choose **Extensions → Install from VSIX…** and open `Editor/LUI.vsix` from your verified SDK.
2. Run **LUI: Choose SDK**. Select the folder containing `SdkManifest.json`. The extension leaves your project pin in place.
3. Open the folder containing `lui.json`. For an app with locked package dependencies, use **LUI: Restore Locked Packages** before checking.
4. Run **LUI: Check Types** and inspect the first entry in **Problems**. [Fix project diagnostics](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/diagnostics/) explains import cycles, type mismatches and rejected declarations.
5. In a trusted project, use **LUI: Run App**. Save your changes before **LUI: Restart App**, which replaces the running instance and its in-memory state.

**LUI: Inspect Layout** starts a separate, restricted instance. Use its tree and diagram to inspect geometry and navigate to source. A project with privileged capabilities may need its intended native host instead.

## Start a project

Use **LUI: Create Project** or follow [Your first window](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/learn/first-project/) in PowerShell or Bash. The tutorial includes the full Luau file, a click event and complete projects for each SDK edition. For a larger app, [split the UI into modules](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/learn/advanced-project/).

| What to build | Where to start |
| --- | --- |
| A themed desktop interface | [Layout and input](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/layout/) · [Appearance](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/appearance/) |
| A dock that groups other applications | [Desktop dock walkthrough](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/desktop/) · [Desktop services](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/desktop/services/) |
| A networked application | [Local WebSocket example](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/networking/) · [Host access](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/capabilities/) |
| A reusable library | [Modules and packages](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/modules/) · [Library catalog](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/libraries/) |

## Check and share

Use the [API reference](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/api/) to find a class, service, property or signal. The [example catalog](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/examples/) includes launch commands and required permissions. Check the [target host](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/platforms/) before selecting a distribution format.

[Build, sign and verify a compiled application](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/packaging/) to ship an LPAC. Keep the optional debug sidecar private because it contains source. Direct2D desktop distributions in this preview include source.

## Build an SDK from source

Framework developers can use the [build guide](https://github.com/gmoddev/LUI/blob/main/docs/BUILD.md) and [testing guide](https://github.com/gmoddev/LUI/blob/main/docs/TESTING.md). For release history see [Preview 6 through 6c](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/release/). For a project pinned to Preview 2 use the [archived SDK guide](https://github.com/gmoddev/LUI/blob/main/docs/SDK-PREVIEW-2-GUIDE.md) and [archived API reference](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.2/api/).
