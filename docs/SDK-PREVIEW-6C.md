# LUI Preview.6c — Project diagnostics

Preview.6c improves diagnostics for schema 2 projects. It addresses [issue #2](https://github.com/gmoddev/LUI/issues/2).

- **Check Types** reports the declaration of an unsupported Luau type function or the location of a no-check directive. The checker still refuses to evaluate user-defined type functions or accept declared files that opt out of checking.
- Type and syntax errors explain what Luau expected, including the expected and inferred types when available. Circular imports report their module chain and the require that closes it. VS Code warns when the project checker reaches its diagnostic cap.
- Desktop launch and preview include the project-relative source location when compilation or import validation identifies one. Restricted projects keep source locations private.

Open the new SDK in VS Code and install its bundled extension update to see these changes there. Existing projects keep their exact SDK pins until you migrate them. Run lui check after switching a copy of the project to Preview.6c.
