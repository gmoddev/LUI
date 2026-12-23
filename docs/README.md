# LUI documentation

Start with the [Preview 6c documentation](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/) to build an app in Luau. You can download a complete project for your SDK edition and compare its code with the expected result.

## Build an application

| Task | Guide |
| --- | --- |
| Set up the SDK | [Install and verify](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/install/) · [VS Code](SDK.md#vs-code) · [Upgrade a project](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/workflow/) |
| Learn the basics | [Your first window](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/learn/first-project/) · [Layout and input](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/layout/) · [Build a modular app](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/learn/advanced-project/) |
| Find a member or a working example | [API reference](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/api/) · [Read a signature](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/reading-the-api/) · [Run an example](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/examples/) |
| Add a library | [Catalog and imports](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/libraries/) · [Modules and dependencies](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/modules/) |
| Track other applications | [Desktop dock](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/desktop/) · [Desktop services](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/desktop/services/) |
| Choose a host | [Platform support](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/platforms/) · [Direct2D](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/direct2d/) · [Headless tools](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/headless/) |
| Package and ship | [Build and sign](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/packaging/) · [Troubleshoot diagnostics](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/guides/diagnostics/) |

See [what changed since Preview 5](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.6c/release/). If your project still pins an older SDK, select the matching version on the website or read the [Preview 2 SDK archive](SDK-PREVIEW-2-GUIDE.md).

## Work on the framework

These links describe the source tree. Some projects, including the experimental service and identity components, require separate builds.

| Task | Reference |
| --- | --- |
| Inspect a generated inventory | [API.md](API.md) and [platform matrix](PLATFORMS.md) |
| Understand the framework | [Architecture](ARCHITECTURE.md) and [application contract](SPEC.md) |
| Build or test LUI | [Build](BUILD.md) and [testing](TESTING.md) |
| Inspect the compiled application format | [LPAC contract and qualification](APPLICATION-PACKAGING.md) |
| Work on presentation quality | [Appearance guide](APPEARANCE.md), [Stage 2 evidence and open gates](PRESENTATION-STAGE2.md), [Gallery](../examples/gallery/README.md), and [appearance decision](decisions/0096-appearance-contract.md) |
| Plan infrastructure and downstream integration | Concurrent roadmap and requirement matrix, PostgreSQL campaign, [service foundations](SERVICE-FOUNDATIONS.md) and [presentation Stage 3](PRESENTATION-STAGE3.md) |
| Implement a custom native provider or embedding host | [Owned native services](NATIVE-SERVICES.md) and ABI headers — advanced integration contracts |
| Build a supervised headless service or use PostgreSQL | [Service runtime](SERVICE-RUNTIME.md), implementation evidence, [Service](../libraries/Service/README.md) and [PostgreSQL](../libraries/PostgreSQL/README.md) |
| Explore identity and session management | [Host contract](IDENTITY-SESSIONS.md), [OIDC evidence](OIDC-EVIDENCE.md) and [managed-host flow](IDENTITY-CODE-FLOW.md) |
| Work on a Windows renderer | [Direct2D native and managed hosts](DIRECT2D.md) |
| Research desktop integration | [Windows and Linux dock proposal](DESKTOP-DOCK.md) and [working example](../examples/desktop-dock/README.md) |
| Maintain the website | [Generation, checks and release inputs](../website/README.md) |

A public Luau API and a host integration interface have different lifetimes and ownership rules. For example, a `NativeHandle` refers to a resource owned by a provider. It is opaque. Consult the provider contract before using its native representation. Only modules listed as public by a library are part of its application API.
