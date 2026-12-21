# Appearance profiles and semantic styling

Stage 2 implements ADR 0096 for TextButton, TextLabel and TextBox, plus semantic
bindings on their existing containers. See [actual qualification evidence](PRESENTATION-STAGE2.md)
before making platform support claims. This source API is not a release announcement.

## Start with intent

```luau
local Window = Instance.new("Window", {
    Title = "Preferences", AppearanceProfile = "Native", ColorMode = "System",
})
local Save = Instance.new("TextButton", {
    Parent = Window, Text = "Apply changes", Variant = "Primary",
    Size = UDim2.fromOffset(180, 44),
})
Window.Visible = true
```

The runtime default remains `Legacy`. Native delegates unspecified control
properties to toolkit defaults. Portable supplies a LUI palette/control theme;
fonts and control behavior still come from native widgets. Portable does not
promise identical pixels across platforms. `PlatformService:Supports("AppearanceProfiles")`
reports implementation admission; it does not certify native usability or qualify
every backend. Unsupported adapters explicitly reject the new appearance policies.

`Window.ColorMode` is independently `System`, `Light` or `Dark`. System high contrast
wins over decorative application colors. `Window.Density` is `Comfortable` or
`Compact`; it changes theme-provided content padding, not explicit sizes, positions
or UIPadding. This is not an intrinsic layout or text-scaling system.

## Typography and color roles

Use `TypographyRole` (`Display`, `Title`, `Subtitle`, `Body`, `Caption`, `Code`)
instead of repeatedly choosing fonts. Initial logical sizes are 36, 28, 20, 14,
12 and 14 respectively. Headings use Semibold; Code requests the platform's
monospaced family. Explicit font properties override the role. Text properties
continue to inherit from the nearest authored ancestor; getters retain authored
values and can remain nil even when a visible value is inherited.

FontWeight accepts Thin, ExtraLight, Light, Normal, Medium, Semibold, Bold,
ExtraBold and Black (100 through 900). Available font faces remain platform-specific;
no arbitrary font-file loading is added.

Set `BackgroundRole`, `TextRole` and `BorderRole` to semantic colors:

`WindowBackground`, `Surface`, `SurfaceRaised`, `BorderSubtle`, `TextPrimary`,
`TextSecondary`, `TextDisabled`, `Accent`, `TextOnAccent`, `Success`, `TextOnSuccess`,
`Warning`, `TextOnWarning`, `Danger`, `TextOnDanger`, `FocusIndicator`.

The paired foreground/background roles matter. Assigning a literal color clears
the corresponding role; assigning a role clears the literal. Setting nil removes
that binding without resurrecting a previous value. System contrast modes use
platform resources instead of these decorative colors. Application-defined palettes
still require application-specific contrast/accessibility checks.

## Variants and native states

TextButton variants are Standard, Primary, Secondary, Destructive, Ghost and
Outline. Other classes accept Standard only in this slice. Disabled, focus, hover
and press are states, not variants. Enabled=false still governs activation.
Native controls own ordinary state feedback without application Luau callbacks.
Disabled suppresses hover/press, pressed wins over hover, and focus is independent.

Explicit/inherited style properties remain authoritative per property, including
state colors. An explicit foreground can consequently suppress a theme's disabled
foreground; the application owns the readability of that override. High contrast
and visible native focus retain accessibility precedence.

## Reset and customize a window theme

```luau
Save.CornerRadius = 0 -- Explicit square corners, including under Native.
Save:ResetStyle("CornerRadius") -- Restore theme/platform resolution.
Save.TextRole = "TextOnAccent"
Save:ResetStyle("TextColor3") -- Remove both literal and associated role.

local Theme = app:GetService("ThemeService")
Theme:SetWindowTheme(Window, {
    Version = 1,
    Light = { Accent = Color3.fromRGB(21, 93, 168) },
    Dark = { Accent = Color3.fromRGB(142, 197, 255) },
})
local Snapshot = Theme:GetWindowTheme(Window) -- Immutable copied tables.
Theme:SetWindowTheme(Window, nil) -- Remove application palette overrides.
```

Theme definitions accept only Version and optional Light/Dark maps of the fixed
roles. They are validated before installation, copied and bounded by that vocabulary.
Unknown fields, malformed colors, metatables and unsupported versions are refused
without partial changes. There are no callbacks, executable values or asset loads.

Reset is idempotent. Existing nonnullable numeric properties still reject nil;
use ResetStyle to remove an authored corner radius or border width. Theme/profile
changes update retained controls rather than replacing text input or windows.
Native editing, selection, IME, Undo and focus require their separate qualification
gates even when shared identity tests pass.

## Inspect and learn

The existing opt-in isolated inspector shows effective policy, mode/density and
each property's authored/resolved value and source: Local, Inherited, Theme,
Platform, LegacyDefault or Accessibility. Token bindings retain their role name.
Active theme state rules report their state and effective token separately from
the authored variant; a disabled Primary background reports Surface, for example.
Platform delegation is represented by a null shared value, not a fabricated native
font metric. These details stay behind existing inspection grants and size limits;
sensitive nodes do not expose style details through this path.

Run [Gallery](../examples/gallery/README.md) and the [Settings reference](../examples/settings/README.md)
with matching Stage 2 binaries. The retained `examples/gallery/Legacy.luau` is the
Stage 0 comparison fixture. The examples intentionally keep row heights and canvas
extents explicit. Automatic sizing, intrinsic measurements, flexible distribution
and text-scale adaptation remain Stage 3 work.
