# Choose the documentation you need

For application development, start with the
[SDK documentation website](https://gmoddev.github.io/LUI/). It has complete
examples, required setup, expected results and a version selector. You do not
need to build LUI, implement a provider or read the native ABI to make an app.

The website links below describe their pinned Preview.2 SDK. This source checkout
also contains [Preview.5 notes](SDK-PREVIEW-5.md); use current [reflection/API](API.md)
and the [platform matrix](PLATFORMS.md) for source capabilities. Do not assume a
feature in this checkout exists in an older downloaded SDK.

| I want to… | Read |
| --- | --- |
| Create and run an app | [First project](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.2/learn/first-project/) and [SDK setup](SDK.md) |
| Understand a property, method or signal | [API reference](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.2/api/) and [how to read its notation](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.2/guides/reading-the-api/) |
| Use the optional app libraries | [Bundled libraries](https://gmoddev.github.io/LUI/docs/sdk-0.1.0-preview.2/guides/libraries/) |
| Inspect a generated API inventory | [API.md](API.md); this machine-derived inventory is precise, but the website adds usage explanations/examples |
| Understand the framework’s design and invariants | [Architecture](ARCHITECTURE.md) and [application contract](SPEC.md) — deeper engineering reading |
| Build or test LUI itself | [Build](BUILD.md) and [testing](TESTING.md) — framework-contributor workflows, not SDK app setup |
| Distribute a compiled application | [Experimental .lpac contract and qualification](APPLICATION-PACKAGING.md); separate from frozen SDKs and reusable .luipkg libraries |
| Work on presentation quality | [Appearance guide](APPEARANCE.md), [Stage 2 evidence and open gates](PRESENTATION-STAGE2.md), [Gallery](../examples/gallery/README.md), and [appearance decision](decisions/0096-appearance-contract.md) |
| Plan infrastructure and downstream integration | Concurrent roadmap and requirement matrix, PostgreSQL campaign, [service foundations](SERVICE-FOUNDATIONS.md) and [presentation Stage 3](PRESENTATION-STAGE3.md) |
| Implement a custom native provider or embedding host | [Owned native services](NATIVE-SERVICES.md) and ABI headers — advanced integration contracts |
| Build a supervised headless service or use PostgreSQL | [Service runtime](SERVICE-RUNTIME.md), implementation evidence, [Service](../libraries/Service/README.md) and [PostgreSQL](../libraries/PostgreSQL/README.md) |
| Review Development identity/session infrastructure | [Bounded implementation plan and host contract](IDENTITY-SESSIONS.md), focused qualification and remaining gates; no operational authentication or downstream admission implied |
| Review Development OIDC evidence verification | [Pinned-key adapter contract](OIDC-EVIDENCE.md), source-matched qualification and retained failures; complete login/device/transport qualification remains open |
| Review Development managed-host code flow | [Maintained client and ownership contract](IDENTITY-CODE-FLOW.md), native-verifier composition evidence; no CAD server intake or deployment admission |
| Build a lightweight Windows application | [Direct2D for Windows](DIRECT2D.md) and its native and managed entry points |
| Explore a cross-application taskbar | [Windows and Linux desktop dock research](DESKTOP-DOCK.md) (proposal) |

Public Luau APIs and public integration interfaces serve different audiences.
An opaque NativeHandle is an app-visible resource with a defined lifetime; it is
not an exposed toolkit object or a pointer you can invent. Private support
sources bundled by an example are implementation details unless the library
explicitly lists them as public modules.

Use the docs version matching your project pin. Preview releases remain
experimental; platform support is limited to the profiles and gaps stated in
[the platform matrix](PLATFORMS.md). Proposed work and historical qualification
records do not promise that a feature ships in your SDK.
