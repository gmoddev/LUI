# Initial Settings reference

Run `Main.luau` with a Stage 2 WinUI or GTK host on a dedicated test desktop. The
example uses public appearance APIs, semantic typography/colors, native text input,
checkboxes, buttons and existing list/padding/scrolling components. Applying changes
only changes this session; it performs no network, filesystem or notification work.

Test theme/density changes while text is focused/selected, keyboard activation,
empty required fields, restore defaults, narrow/wide resizing and system contrast.
CheckBox remains a native checkbox; no new switch or selection primitive is added.

Row heights and canvas extent are explicit. Text scaling, long translations and
narrow widths can clip; this fixture does not emulate intrinsic measurement with
application-specific resize calculations. These are explicit Stage 3 requirements.
Appearance code existing in both backends does not imply their native qualification
gates have passed. See the [Stage 2 evidence report](../../docs/PRESENTATION-STAGE2.md)
for actual tested profiles.
