# LUI

LUI is an application framework for Luau. Build desktop apps with Instances, properties, signals and services, or use the headless host for tools and network programs. LUI handles layout, scheduling and object lifetimes.

**[SDK Preview 6c](https://github.com/gmoddev/LUI/releases/tag/sdk-v0.1.0-preview.6c)** is available for Windows x64 and Linux x64. The installer and SDK archives are unsigned. [Choose an edition and check the download](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/install/) before installing.

```lua
local Window = Instance.new("Window", { Title = "Hello" })
local Button = Instance.new("TextButton", {
    Text = "Click",
    Parent = Window,
})
Button.Activated:Connect(function()
    print("[LUI:Example] Hello")
end)
Window.Visible = true
```

## Get started

Start with [your first window](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/learn/first-project/) or [upgrade an existing project](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/workflow/). The [documentation site](https://gmoddev.github.io/LUI/) includes the [API reference](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/api/), [25 libraries](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/libraries/) and [40 bundled examples](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/examples/).

[Preview 6](docs/SDK-PREVIEW-6.md) introduced compiled applications, external window controls, appearance profiles and an experimental Direct2D renderer. [Setup](tools/setup/README.md) offers three Windows editions. [Preview 6c](docs/SDK-PREVIEW-6C.md) improves project diagnostics and the bundled VS Code extension.

- [Try the desktop dock](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/desktop/) alongside the existing shell.
- [Choose a host](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/platforms/) and check which features it implements.
- [Build, sign and verify an app](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/packaging/) and keep the optional debug sidecar private.

To build the framework from source, follow these steps.

1. Follow the [build guide](docs/BUILD.md).
2. Run [hello.luau](examples/hello.luau) or the [modular application](examples/modular/README.md).
3. Explore the [launcher dashboard](examples/dashboard/README.md) and the [10,000-item conversation](examples/conversation/README.md).
4. Compare current control styling in the [Gallery baseline](examples/gallery/README.md).

## Features

- Roblox-like Luau Instances, signals, services and generated types.
- Logical layout, clipping and scrolling with per-window appearance profiles and semantic colors.
- Native text editing, bounded Unicode selection/composition and password controls.
- Owned reusable state, scopes and virtual collections; asynchronous declared images.
- Declared modules, locked dependencies, project-wide checking, native preview, VS Code tooling and compiled distributions.
- Capability-gated native integration, clipboard and file dialogs, bounded HTTP, WebSocket, TCP and UDP services.
- Experimental owned native buffers/handles/async services, scoped storage and Windows notifications/tray.

Capability availability depends on host grants and platform support. Tests and examples use synthetic data. Application execution never downloads undeclared modules or image assets.

## Documentation

Suggestions and bug reports are welcome. We are not accepting pull requests or
code contributions for now because the project is changing quickly. See the
[contribution guide](CONTRIBUTING.md) for details.

- [Implemented API](docs/API.md) and [Luau types](types/LUI.d.luau)
- [Architecture](docs/ARCHITECTURE.md), [invariants](docs/INVARIANTS.md) and [compatibility](docs/COMPATIBILITY.md)
- [Application contract](docs/SPEC.md) and [project host](docs/PROJECT-HOST.md)
- [Owned native services](docs/NATIVE-SERVICES.md) and [native integration example](examples/native-integration/README.md)
- [Testing](docs/TESTING.md), [performance](docs/PERFORMANCE.md) and [platform support](docs/PLATFORMS.md)
- [Product roadmap](ROADMAP.md) and [contributing](CONTRIBUTING.md)
- [Appearance guide](docs/APPEARANCE.md), [Stage 2 evidence](docs/PRESENTATION-STAGE2.md), and [presentation baseline](docs/PRESENTATION-BASELINE.md)
- Concurrent infrastructure roadmap, PostgreSQL campaign, and [presentation Stage 3](docs/PRESENTATION-STAGE3.md)

## Repository layout

| Path | Responsibility |
| --- | --- |
| `runtime/`, `ui/` | VM, scheduling, Instances, services, input, layout and styles |
| `backends/` | Native platform hosts and preview adapters |
| `native/` | C interfaces and C++ host facade |
| `tools/`, `vscode/` | CLI, checking, packaging and editor tools |
| `types/`, `docs/` | Generated API definitions and technical guides |
| `tests/`, `examples/` | Conformance, integration and synthetic applications |

## License

LUI source and documentation use the [MIT License](LICENSE). Dependencies retain their own licenses and notices; see [third-party notices](third_party/licenses) and the notices distributed with each dependency.
