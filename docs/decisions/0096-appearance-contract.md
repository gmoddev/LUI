# 0096. Compatible native and portable appearance

**Status:** Accepted and implemented in the Stage 2 source vertical slice.
The shared resolver, WinUI 3 and GTK4 adapters, reflection, declarations and
examples implement this contract. [Stage 2 evidence](../PRESENTATION-STAGE2.md)
distinguishes passing checks from remaining native qualification blockers.

## Problem and scope

`ui/style/Style.cpp` preserves authored values in `Node::StyleProperties`, but
projects a fully resolved `__Style` object. WinUI and GTK cannot distinguish an
omitted corner radius from an explicitly assigned zero. Both consequently apply
some shared fallback values over toolkit defaults. Theme detection exists, but
portable semantic colors, variants and value-source inspection do not.

Extend this existing authority. Do not introduce a competing Luau theme scheduler,
native layout algorithm, renderer, or per-component theme service. Ordinary
controls retain native input, focus, editing and accessibility. Appearance work
must preserve the ownership, privacy, headless and layout invariants.

## Compatibility and API surface

The names below are implemented in Stage 2 source; existing published SDKs do
not acquire them. Build matching binaries and generated declarations.

| API | Contract |
| --- | --- |
| `Window.AppearanceProfile` | `Legacy` (default), `Native`, `Portable`; window-scoped, inherited by its content, not arbitrary nested profiles in the first implementation |
| `Window.ColorMode` | `System` (default), `Light`, `Dark`; system high contrast overrides the effective mode |
| `Window.Density` | `Comfortable` (default), `Compact`; a separate layout/theme choice, not another color scheme |
| `GuiObject.Variant` | Class-validated intent; initial `TextButton` vocabulary: `Standard`, `Primary`, `Secondary`, `Destructive`, `Ghost`, `Outline` |
| `GuiObject.TypographyRole` | Optional `Display`, `Title`, `Subtitle`, `Body`, `Caption`, `Code`; expands to font properties below explicit authored text styles |
| `GuiObject.BackgroundRole`, `TextRole`, `BorderRole` | Optional semantic bindings for the corresponding color property |
| `GuiObject:ResetStyle(PropertyName)` | Removes that local declaration, including its associated role binding; see reset rules below |
| `ThemeService:SetWindowTheme(Window, Definition)` | Validates and copies a bounded theme before atomically replacing the window's theme; nil removes the application theme |
| `ThemeService:GetWindowTheme(Window)` | Immutable authored theme snapshot, not backend resources or mutable internal tables |

`Legacy` preserves current property getter defaults, resolution, inheritance and
native projection. Existing applications do not change appearance merely by
upgrading. New templates may explicitly opt into `Native` only after qualification;
do not change the runtime default in this campaign.

`Native` delegates an unspecified property to its toolkit style when that property
has a meaningful native default. On WinUI delegation clears the LUI local value;
on GTK it removes the LUI override rather than emitting a zero/default CSS rule.
Toolkit resources remain live across theme changes. LUI still owns semantics,
logical bounds, supported variants, fallbacks and accessibility policy.

`Portable` supplies a LUI control theme and semantic palette for consistent design
intent. It does not promise pixel-identical font rasterization or native controls.
Native controls still provide ordinary behavior. A profile missing from a backend
must be capability-queryable and explicitly refused; never silently claim it.
Within a supported profile, a property with no meaningful toolkit default uses
the documented LUI fallback. Headless resolution records delegation without
loading a presentation toolkit or inventing native font metrics.

`Compact` changes theme-provided content spacing and preferred sizes. It does not
overwrite explicit `Size`, `Position`, padding or constraints, or shrink accessible
targets without qualification. Native profiles may retain platform minimums.

## Value sources and precedence

Resolve each property independently, in this order:

1. Required accessibility override, principally system high-contrast colors and
   the independent visible focus indication.
2. Local literal or local semantic-role declaration.
3. Nearest authored ancestor declaration for an inheritable property.
4. Active variant/state rule, variant base, then control theme/typography role.
5. Platform control default when delegated by the Native profile.
6. Existing LUI fallback where none of the above supplies the property.

Only `TextColor3`, `TextSize`, `FontFamily`, `FontWeight` inherit in the first
implementation. A parent's fallback or automatically selected control style does
not become an authored inheritance override. Explicit `TypographyRole` expands to
inheritable text declarations; a nearer explicit text property wins. All local
text declarations outrank ancestor text declarations. In a node, an explicit font
property outranks its typography role. Rich-text runs and new line-height semantics
are outside this first contract.

Style getters continue to return authored values or their existing public defaults;
they do not become resolved-value queries. The opt-in inspector reports separately
`Property`, `AuthoredValue`, `ResolvedValue`, `Source`, optional `Token`, effective
profile/mode/density and active state. Sources distinguish `Local`, `Inherited`,
`Theme`, `Platform`, `LegacyDefault`, `Accessibility`. Respect existing inspection
grants, redaction and byte limits; never export raw toolkit objects or private data.

### Reset and mutation rules

- Omission is different from explicitly assigning a default, including `0`, `false`
  or `Normal`. Explicit zero radius remains square in Native mode.
- Existing nullable text/color properties retain nil-as-inherit/native behavior.
  Existing nonnullable numeric properties do **not** begin accepting nil.
- `ResetStyle("CornerRadius")` removes the local corner declaration; resolution
  resumes from theme/platform/fallback. `ResetStyle("TextSize")` can reveal an
  ancestor value. Reset is idempotent; invalid property names fail before mutation.
- Assigning a literal color clears its local role binding. Assigning its role
  clears the local literal. The last successfully validated assignment wins.
  Removing a role removes the color declaration; it does not resurrect a hidden
  previous literal. Clone copies authored declarations and re-resolves in its new
  window; it does not copy backend brushes or the old window's resolved values.
- Reject invalid profiles, modes, variants, roles, weights and malformed theme
  tables atomically. Errors use normal nonmodal diagnostics, never modal dialogs.
- Profile/mode/density/theme mutation is batched on the owner. It must not recreate
  native controls, change Instance identity, steal focus, cancel IME composition,
  replace text/selection/Undo, or discard workbench content.

## Theme definitions, typography and state

Theme definitions have `Version=1` and optional `Light`/`Dark` color maps. The first
version accepts only the fixed color roles below (no arbitrary executable values,
callbacks, assets, gradients or unbounded user-defined role graphs). Each supplied
color is a validated Color3; omitted roles use the selected profile palette. Reject
unknown keys, cycles, excessive depth and unsupported versions before installation.
Packages remain ordinary declared optional resources; importing a library starts
no service, subscription or theme polling.

Initial roles: `WindowBackground`, `Surface`, `SurfaceRaised`, `BorderSubtle`,
`TextPrimary`, `TextSecondary`, `TextDisabled`, `Accent`, `TextOnAccent`, `Success`,
`TextOnSuccess`, `Warning`, `TextOnWarning`, `Danger`, `TextOnDanger`, `FocusIndicator`.
Paired foreground/background roles must be qualified together in each palette.
No hex palette in the UX review is adopted as an accessibility-qualified default.
App palettes do not replace the system high-contrast map.

Expand FontWeight compatibly with `Thin`=100, `ExtraLight`=200, `Light`=300,
`Normal`=400, `Medium`=500, `Semibold`=600, `Bold`=700, `ExtraBold`=800, `Black`=900.
Native adapters select available faces deterministically; do not load undeclared
font files. Native unspecified text uses toolkit font defaults. Semantic typography
roles and explicit values use logical units and must enter future measurement
cache keys and invalidation. Final role sizes require native capture qualification.

Variant is intent, not state. `Enabled`, focus and native pointer/press state remain
authoritative; disabled is not a variant. `Pressed` wins over `Hover`, disabled
suppresses both, and missing state properties fall back to variant base then
control theme. Local/inherited explicit styling still takes precedence per property.
Focus indication is an additive independent layer, including keyboard focus while
hovered/pressed. Invalid/read-only/selected states come from actual control or
component semantics. `Busy` belongs to an asynchronous component contract; changing
its visuals alone must not secretly change activation or disabled semantics.

Ordinary native hover/press transitions execute in native retained states without
per-frame Luau writes. Shared state meaning and accessibility remain authoritative;
native notifications are queued through the owner where required. State rules must
not independently change shared layout bounds. Size-changing effects/motion require
a separate geometry contract and are excluded here.

## Accessibility, invalidation and geometry

System high contrast has precedence over decorative application colors in every
profile. Use dynamic platform system resources with appropriate control roles,
including selected content, disabled content and focus. Do not implement high
contrast as one hardcoded black/white palette. The design oracle uses symbolic
system colors; real mappings require independent WinUI and GTK evidence.

Preserve authored text size and geometry under high contrast. Do not remove the
focus indication with a zero border. Text scaling must eventually feed intrinsic
measurement rather than be clipped into fixed bounds; before Stage 3, Gallery
records these limitations rather than claiming autosizing support. Reduced-motion
preference will gate future motion; no animation subsystem is introduced here.

Cache effective styles with dependency invalidation for authored style, inheritable
ancestors, profile, mode, palette revision, density, typography and native settings.
No theme polling or hidden work is added to headless/idle applications. Equal
effective projections do not trigger native updates. GTK 4.14 remains supported;
do not require GTK 4.16 CSS custom properties or libadwaita for core themes.

`StyleGeometryValue` currently reflects local properties. Before enabling new
profiles, geometry/occlusion code must consume facts derived from the **effective**
appearance or conservatively mark uncertain native decoration as nonopaque. Native
delegation must not report an opaque square rectangle based on legacy defaults.
Logical hit regions, clipping and actual visual presentation must stay coherent.

## Conformance and implementation exits

Run `python tests/presentation/AppearanceContract.py`: 30 declarative cases in
`AppearanceCases.json` exercise precedence, omission/zero, reset, inheritance,
semantic roles, state ordering, high contrast and rejection. This is an executable
design oracle over normalized inputs, not proof of current runtime implementation
or a complete public input validator. Stage 2 replays these expectations through
production C++ selection/role/state primitives and separately tests actual public
resolution, setter validation and reset behavior. See the Stage 2 record for the
passing suites and remaining native gates.

Native and lifecycle exits, beyond the pure oracle:

| ID | Required observation |
| --- | --- |
| N01 | Legacy fixture retains existing projections and layout |
| N02 | Native omission restores toolkit resources; explicit zero and reset remain distinct |
| N03 | Native/Portable changes preserve Instance/native identities, text, selection, IME, Undo and focus |
| N04 | Theme changes update all dependent controls without recreation or lost docking content |
| N05 | Hover/press/focus/disabled combinations work with keyboard and pointer on both backends |
| N06 | High contrast wins over application colors, including selected/disabled/focus presentations |
| N07 | Reparent/clone/destroy invalidate correctly; no stale theme subscriptions or native resources |
| N08 | Geometry/occlusion facts match resolved appearance, including rounded/translucent native defaults |
| N09 | Public setters reject invalid input without partial mutation; diagnostic output stays nonmodal |
| N10 | Headless, browser and unsupported profiles expose their actual capabilities and fallbacks |
| N11 | Theme/profile changes and idle work meet the baseline campaign budgets |
| N12 | Generated reflection, Luau types and API docs match only implemented APIs |

A Windows-only result never qualifies GTK or browser behavior. Screenshots do not
qualify keyboard, assistive technology, native text editing or performance.

## Alternatives and staged delivery

Removing backend assignments globally breaks existing defaults. A fully custom
renderer duplicates native input/accessibility. A Luau-only theme resolver cannot
correctly restore toolkit resources or preserve geometry authority. A complete CSS
clone is unnecessary. Shipping many themes before the Native/Portable contract is
qualified increases the matrix without proving its foundations.

Stage 2 first implements the contract for labels, buttons and text input, with
semantic colors and basic typography. Adaptive measurement is Stage 3. Icons and
additional native controls follow application needs. Window materials, general
motion, rich text and retained drawing are later decisions. This decision does not
alter docking ownership, FFI, package loading or the extension ABI.
