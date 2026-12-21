# LUI Gallery: appearance and native controls

`Main.luau` demonstrates the Stage 2 public appearance APIs: Legacy/Native/Portable
switching, System/Light/Dark modes, density, six button variants, typography roles,
native interaction states, retained text editing, explicit overrides and reset.
Use matching source-built binaries and declarations; historical SDK downloads do
not contain this new surface. See the [appearance guide](../../docs/APPEARANCE.md).

Run on a dedicated test desktop (the app opens a window):

```powershell
<WinUI-host>/Lui.WinUI.exe examples/gallery/Main.luau
```

```sh
<GTK-host>/lui-gtk --script examples/gallery/Main.luau
```

Use only synthetic input. Compare light/dark/high contrast, scale 1/2, narrow/wide
windows, keyboard focus and disabled controls. Row heights and the canvas extent
are explicit. Narrow windows and increased text scale can clip; intrinsic text
measurement and automatic layout remain Stage 3 work.
The sample does not change OS settings, access the clipboard or request services.
It must not be launched over someone's active game for automated qualification.

Headless validation and repeatable shared measurements:

```powershell
python tests/presentation/Baseline.py --runtime <LuiRuntime.dll> --output build/presentation/Report.json
```

This command creates no native windows. It captures projected styles and logical
bounds, exercises save/edit/resize/theme delivery, and measures owner operations.
It is not a screenshot generator or a native performance measurement.
`Baseline.py` deliberately executes `Legacy.luau`, the byte-preserved Stage 0
fixture. It compares old defaults and explicit styles; omitted Legacy properties
are not pristine toolkit defaults. Run `python tests/presentation/Examples.py
--runtime <runtime-library>` to exercise the new Gallery and Settings actions.
See [the campaign baseline](../../docs/PRESENTATION-BASELINE.md) for budgets and
[Stage 2 evidence](../../docs/PRESENTATION-STAGE2.md) for actual native captures,
measurements and remaining blockers.
