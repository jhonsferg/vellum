# Architecture

## Overview

vellum is a native Markdown viewer and editor, with no web or hybrid engine. Making the most of
the hardware, the GPU in particular, is a first-order requirement, so drawing goes through
[Skia](https://skia.org/) (Ganesh over Vulkan) instead of software or browser composition.

Two languages are used on purpose: **C11** for the parsing core (a well-bounded,
performance-sensitive task with no UI or GPU state) and **C++20** for everything that does need
that state. [coding-standards.md](coding-standards.md) sets the rule for crossing that border.

## Data flow

```mermaid
flowchart LR
    MD[.md file] --> PRE["editor::preprocess\nfront matter, footnotes"]
    PRE --> MDCORE["mdcore (C11)\nmd4c + arena-allocated AST"]
    MDCORE --> WRAP["mdcore.hpp (C++)\nRAII wrapper"]
    WRAP --> PB["render::ParagraphBuilder\nAST to SkParagraph, lazily"]
    PB --> DR["render::DocumentRenderer\nSkCanvas"]
    DR --> GPU["Skia / Ganesh / Vulkan"]
    GPU --> WIN["platform (SDL3)\nwindow and swapchain"]

    EDIT["editor::TextBuffer"] -.changed text.-> PRE
    WIN -.input events.-> APP["app::Application"]
    APP --> EDIT
    UI["ui: menus, tabs, panels, dialogs"] -.actions.-> APP
```

The source always goes through `mdcore`, which turns it into an immutable AST in C. C++ code
consumes it only through `mdcore.hpp`. `ParagraphBuilder` walks the tree and builds the blocks
of the document; text blocks are laid out only when they come near the screen. In the editor,
`DocumentRenderer` lays out the source line by line, and in the live view it hides the markers
of the lines without the cursor.

## Modules

| Module | Language | Responsibility |
|---|---|---|
| `mdcore` | C11 | Parses Markdown (with md4c) into its own AST, behind an opaque C API. |
| `render` | C++ | AST to Skia drawing; GPU context, images, code highlighting, diagrams, formulas, PDF and HTML export. |
| `editor` | C++ | Text buffer, undo, search, text operations, spelling, preprocessing. |
| `platform` | C++ | SDL3: window, Vulkan surface, input, IME, clipboard. |
| `ui` | C++ | Menus, toolbar, tabs, panels, dialogs and command palette, all drawn by vellum. |
| `app` | C++ | Entry point and orchestration: tabs, session, recovery, export, settings. |
| `i18n` | C++ | Interface translations. |

## Platform differences

The same code runs on Linux and Windows; these are the places where it differs.

| What | Linux | Windows |
|---|---|---|
| Settings | `$XDG_CONFIG_HOME` or `~/.config`, in `vellum/` | `%APPDATA%\vellum` |
| Session, recent files, unsaved work | `$XDG_STATE_HOME` or `~/.local/state`, in `vellum/` | `%LOCALAPPDATA%\vellum\state` |
| Cache | `$XDG_CACHE_HOME` or `~/.cache`, in `vellum/` | `%LOCALAPPDATA%\vellum\cache` |
| Fonts | bundled, then the system's through Fontconfig | bundled only |
| Skia libraries | static, linked as a rescanned group | `*.lib`, built before configuring, `/MD` runtime |
| Desktop integration | `packaging/linux/` | `packaging/windows/` |

On machines with several graphics devices, the one driving the screen is preferred
(`render/gpu_choice.h`), which avoids copying every frame from one device to the other.

Every non-trivial structural decision is recorded in [adr/](adr/) with its reasoning: this page
describes the result, the records describe why.
