# ADR 0007: the interface is drawn by vellum, without wxWidgets

**Status:** Accepted. Supersedes [ADR 0005](0005-wxwidgets-native-menus.md).

## Context

ADR 0005 proposed wxWidgets for native menus and dialogs. In practice the menu ended up drawn
with Skia in the SDL3 window, and all that was left of wxWidgets was a hidden frame that started
GTK and served its events in the main loop.

## Decision

vellum draws everything inside the window with Skia (Ganesh over Vulkan). The desktop provides
the window frame. Notices, questions and the open, save and export choosers are drawn inside the
window too: no external program is launched (they used to be `zenity` or `kdialog`).

## Consequences

- One large dependency less, and no GTK inside the process.
- A single event loop.
- The look of menus and tabs is our responsibility, and it is the same on every system.
- No screen reader support: a drawn interface exposes no accessibility. A known limitation.
- The same dialogs serve Windows, where they also list the drives.
