# LUI Preview.6 — Compiled apps, desktop integration and Direct2D

Preview.6 adds quite a bit for anyone building desktop apps and headless tools in Luau. You can now ship a compiled app without including your source files, work with windows from other apps and try a lighter Windows renderer.

### What’s new since [Preview.5](https://github.com/gmoddev/LUI/releases/tag/sdk-v0.1.0-preview.5)

- **Compiled apps.** Build, sign and verify a `.lpac` package. Keep the optional `.ldbg` file for debugging and give users a standalone app they can run without installing LUI.
- **Desktop integration.** Try `Examples/desktop-dock`. Drag your editor and terminal into the same group, then select either window to bring it forward, minimize it or restore it. You can also nest groups or create one just for the current session.
- **Direct2D on Windows.** The new native host can run supported projects without .NET. In our three-monitor taskbar test, private memory dropped from 113 MiB with WinUI to 31 MiB with Direct2D.
- **Appearance.** Customize controls with appearance profiles, semantic styling and system-aware color modes.
- **Headless services.** The source tree adds support for long-running services, resource limits and PostgreSQL, along with experimental sign-in and session management.

### Trying the SDK

Extract the full archive into a fresh folder. On Linux, keep executable permissions and install GTK 4.10 or later for desktop apps. Run **lui.cmd doctor** on Windows or **./lui doctor** on Linux. You can install **Editor/LUI.vsix** in VS Code and select your SDK folder.

### Before you upgrade

WinUI is still the default. Direct2D supports a smaller set of controls, and the windows you can manage depend on your desktop environment. The optional service and identity components require separate builds. Keep your current SDK and try Preview.6 on a copy of your project.

> [!WARNING]
> **Both SDK downloads are unsigned.** Windows may warn that it can’t identify the publisher. Leave your security protections enabled. Before extracting the SDK, compare its SHA-256 hash against the matching `.sha256` file using `Get-FileHash` on Windows or `sha256sum` on Linux.
>
> I’m working to get LUI accepted into an open source code signing program so I can sign future releases. If you’d like to help, [star LUI on GitHub](https://github.com/gmoddev/LUI) and download the preview for your platform. That helps me show how many people are interested in the project and trying it out.

### Preview testing

We checked all 40 bundled examples on each platform. The extracted SDKs passed 55 Windows checks and 54 Linux checks, including a signed standalone app after moving the SDK away. These checks used private Windows desktops and Ubuntu 24.04 with Xvfb. Physical displays, assistive technology, a clean Windows VM, Linux window management under Wayland and production identity deployments remain unverified. The separate taskbar app and mobile projects are outside this release. The Preview.5 DeveloperJourneys folder and separate package guide are not included in these archives.
