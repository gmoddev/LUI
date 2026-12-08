# Product roadmap

LUI is experimental. The [platform matrix](docs/PLATFORMS.md) distinguishes tested configurations from planned support. These are acceptance gates, not delivery dates.

## Available in the current experimental profile

- Shared Instances, reflection, lifecycle, layout, input and capability enforcement.
- Windows WinUI 3 and selected Linux GTK4 application workflows.
- Declared modular projects, static checking, preview/editor tooling and relocatable application folders.
- Bounded TCP/UDP/HTTP/TLS, native primitive methods/signals and platform services.
- Scrolling/clipping/stacking, portable styles, text/password input, async declared images and virtual collections.
- Experimental owned native buffers, managed handles, async requests/progress and safe retirement; scoped Windows/Linux storage and Windows notifications/tray.

## Owned native services

The separately versioned x64 ABI v2 implements owned binary buffers, opaque managed handles, asynchronous requests, cancellation, ordered progress, backpressure, fixed errors and cooperative retirement. ABI v1 remains supported. V2 remains experimental and unfrozen; see [the service guide](docs/NATIVE-SERVICES.md).

The independent Rust fixture covers Windows/Linux debug/release interoperability, captured loading and stuck shutdown. Storage is explicitly installed by a trusted embedder. Windows supplies notification/tray integration; GTK reports them unsupported. Application cryptography, data protection and protocols require application-specific acceptance.

## Concurrent application infrastructure

Advance [the infrastructure campaign](docs/INFRASTRUCTURE-CAMPAIGN.md) alongside
presentation qualification. The first major deliverables are an optional maintained
libpq provider and sustained headless service execution, reusing owned native
services, existing networking and captured provider loading. Protected credential
resolution and durable local SQLite qualification move earlier as reusable
dependencies. Native rendering, identity and provider/configuration investigations
can proceed independently with bounded scopes.

[The PostgreSQL plan](docs/POSTGRESQL-CAMPAIGN.md) defines transaction ownership,
typed results, cancellation, pooling and uncertain commit outcomes.
[Service foundations](docs/SERVICE-FOUNDATIONS.md) records actual host/network
capacity limits and the credential, persistence, rendering and authentication
qualification plans. No PostgreSQL/identity/credential provider is implemented by
these plans. The new focused headless preflight runs existing APIs; it does not
qualify a long-running service or replace application workloads.

PSAP-CAD supplies the primary downstream application-level qualification workload,
with no reverse build/runtime dependency or duplicate transactional reference app.
Its DX/baseline SDK integration entry gates remain open; owner-authorized pure
Luau/direct SQL R-01/R-02 work already advances independently. Later LUI capability
milestones may be integrated provisionally against exact reviewed revisions/artifacts. Completion
of every presentation or infrastructure milestone is not an upstream development
prerequisite. Keep framework, downstream, security and operational claims distinct.

## Qualified experimental browser profile

The experimental shared-runtime worker and DOM host now have captured modular
and conversation deployments and a completed selected Linux/X11/software
acceptance pass in Chromium/Firefox/Playwright WebKit. Shared native/browser
module/cycle/isolation/task fixtures, full native regressions, published DOM
latency ceilings, lifecycle stress, CSP/refusals and selected Firefox real IME
and Orca sessions pass. [The browser guide](backends/browser/README.md) and
[platform matrix](docs/PLATFORMS.md) state exact scope and remaining limits.
HTTP, native raw sockets, arbitrary extensions and other uninstalled browser
services remain explicitly unavailable.

## Dynamic Surface Presentation (DSP-1)

A dedicated FrameSurface adds bounded owned CPU pixels and latest-frame-wins
scheduling. WinUI registers the matching fenced native presenter when available;
GTK4 implements owned CPU texture presentation. Query the capability at runtime.
See [presentation ownership](docs/WORKBENCH-PRESENTATION.md), the [GTK contract](backends/gtk4/README.md)
and [Preview.5 notes](docs/SDK-PREVIEW-5.md). Shared/headless tests do not qualify
native scanout. No application-supplied GPU, zero-copy, browser/mobile, 4K or
physical latency guarantee is implied.

## Presentation and developer experience

[Stage 2](docs/PRESENTATION-STAGE2.md) implements the initial TextLabel,
TextButton and TextBox appearance slice: window policies, semantic roles,
typography, variants, reset and style-source inspection. Gallery and the initial
Settings reference use public APIs. Existing applications retain Legacy by default.
[ADR 0096](docs/decisions/0096-appearance-contract.md) remains the authority.

Continue the native qualification gates and [Stage 3 measurement/layout](docs/PRESENTATION-STAGE3.md)
in parallel with independent infrastructure work. Prioritize native appearance,
adaptive sizing, icons/choice controls, incremental virtual collections/tables,
keyboard workflows and retained workspaces. Reuse existing docking/window metrics
for mixed-DPI, monitor removal and recovery tests under network/render load.
Fixed row/canvas sizes remain explicit until measured layout exists. Defer
materials, generalized motion and drawing. The Stage 2 record retains actual
captures, regressions and blockers; a final passing batch does not explain earlier
GTK p95 breaches or complete platform qualification.

## Developer usability

The following download/tooling observations describe the retained Preview.2
release. The current source contract is summarized in [Preview.5](docs/SDK-PREVIEW-5.md);
versioned website tutorials and source-library SDK pins retain their own scope.

Preview.2 provides a portable Windows SDK, offline VSIX, exact project pins,
workbench and command starters, eight optional modules and four examples.
Native Run, explicit Restart App, source enrollment and actionable diagnostics
support the development loop. The independent inspector visualizes shared layout
and refuses privileged project execution. Versioned docs retain both preview.1
and preview.2 tutorials, practical guides and generated API/library references.

The packaged SDK passes a native app launch, callback and exit, plus a real
VS Code journey on the selected Windows 10 LTSC virtual recipient without a
global .NET SDK or system C++ runtime. Earlier test installations remain in that
OS. Windows and Linux each pass 43 native suites and 59 editor tests. These
automated Linux checks do not qualify a fresh Linux SDK or real Linux editor
recipient. The binary download is an unsigned experimental Windows x64 preview.
Windows 11, physical Windows IME, signing, ordinary downloaded-file trust and
human first-session usability retain independent gates. Application-authored
tests and stronger saved-generation identity remain further development work.
New user-selected document IO, native menus and window customization need explicit
API design before implementation. See [the SDK guide](docs/SDK.md). Published
preview.1 assets, tag and project pins remain unchanged. GTK performance work is
separate from this SDK release.

## Android and iOS

Native Android Views and UIKit are the selected host approaches. Android has
experimental emulator coverage for controls, input, accessibility metadata,
offline storage/recovery and application workloads. Qualify each OS independently
on real devices, including touch, IME, safe areas, accessibility, suspend/resume,
background restrictions and process recreation. Emulator results do not qualify
physical Android devices; the Apple build/device path remains open.

## Stable distribution

Establish signed packages, update authenticity/recovery, dependency provenance, reproducibility, compatibility/migration guidance and a declared support matrix. Accessibility, performance and security qualification accumulate throughout development; experimental platforms do not inherit stable status.

macOS and additional interop/rendering options remain future evaluation work.
