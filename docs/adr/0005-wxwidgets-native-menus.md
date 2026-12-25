# ADR 0005: wxWidgets for native menus

**Status:** Superseded by [ADR 0007](0007-own-interface-without-wxwidgets.md)

## Context

vellum drew its menu with Skia in the SDL3 window. It did not look native, did not use system
shortcuts and had no native file dialogs.

## Decision

Use **wxWidgets** for native menus and file dialogs, keeping SDL3 and Skia for the content.

| Option | For | Against |
|---|---|---|
| wxWidgets | native on three platforms, menus and dialogs, mature | heavy, two event loops |
| GTK 3 | light on Linux | not portable without rewriting |
| Drawn with SDL3 and Skia | no dependencies, full control | not native, more work |
| Cocoa and Win32 directly | fully native | one implementation per platform |

## Consequences

Expected benefits: native menus, shortcuts and dialogs. Expected costs: a heavy dependency, two
event loops to reconcile and a fragile parent-child relationship between windows.
