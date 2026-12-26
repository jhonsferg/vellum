# vellum

A native Markdown viewer and editor. Everything inside the window is drawn on the GPU with
[Skia](https://skia.org/) over Vulkan: no web engine, no Electron, no widget toolkit and no
external programs.

![vellum showing a document with its outline](docs/images/preview-outline.png)

## Highlights

- **Reading:** CommonMark and GitHub extensions, footnotes, alerts, emoji, tables, task lists,
  local and remote images (PNG, JPEG, WebP, GIF, BMP, SVG), badges and a subset of HTML.
- **Writing:** an editor with line numbers and syntax colouring, a split view, and a live view
  that hides the markers everywhere but on the line you are editing.
- **Technical documents:** highlighted code, LaTeX formulas, and Mermaid, PlantUML and DOT
  diagrams drawn without a browser.
- **Large files:** only what is on screen is laid out. A 68,000-line guide stays responsive,
  including in split view.
- **Self-contained:** its own fonts and spelling dictionaries, its own menus and dialogs.
- **Export:** PDF with working links, single-file HTML, and printing.
- **Languages:** interface in Spanish and English; spell checking in eleven languages.

## Screenshots

| | |
|---|---|
| ![Split view](docs/images/split-view.png) | ![Live view](docs/images/live-view.png) |
| **Split view:** write on the left, read on the right | **Live view:** formatted while you type |
| ![Diagrams and formulas](docs/images/diagrams.png) | ![Light theme](docs/images/light-theme.png) |
| **Formulas and diagrams** | **Light theme** |
| ![Command palette](docs/images/command-palette.png) | ![Find and replace](docs/images/find-replace.png) |
| **Command palette** (`Ctrl+K`) | **Find and replace** (`Ctrl+H`) |

![vellum on Windows](docs/images/windows/window.png)

**The same application on Windows**

## Status

| Platform | State |
|---|---|
| Linux | Developed and tested on Arch Linux (KDE Plasma on Wayland, AMD GPU). Builds from a fresh clone on Fedora 45 and Debian 13. |
| Windows | Builds and passes its tests on Windows 11 (hybrid AMD and NVIDIA laptop). The installer has not been tried yet. |
| macOS | Not a target yet. |

It needs a GPU with a Vulkan driver. The drawn interface is not exposed to screen readers.

## Install

Download the file for your system from the
[latest release](https://github.com/jhonsferg/vellum/releases/latest):

| System | File | Install |
|---|---|---|
| Windows 10 and 11 | `...-windows-x64.exe` | run it, or unpack the `.zip` |
| Debian 13, Ubuntu 26.04 | `.deb` of your system | `sudo apt install ./file.deb` |
| Fedora 45 | `.rpm` | `sudo dnf install ./file.rpm` |
| Arch Linux | `.pkg.tar.zst` | `sudo pacman -U file.pkg.tar.zst` |
| Other distributions | `.AppImage` | `chmod +x file.AppImage`, then run it |

The files are not signed, so Windows SmartScreen warns before running the installer. Each release
lists the checksums, and `gh attestation verify <file> --repo jhonsferg/vellum` checks where a file
was built.

To build it yourself on Arch Linux, as a package that `pacman` can remove:

```bash
git clone --recurse-submodules git@github.com:jhonsferg/vellum.git
cd vellum/packaging/arch
makepkg -si
```

The first build downloads and compiles Skia, which takes a while and several gigabytes of disk.

| System | Guide |
|---|---|
| Arch, Debian, Fedora: tools, building, installing | [docs/building.md](docs/building.md) |
| Windows: tools, building, installer | [docs/building-windows.md](docs/building-windows.md) |

There are no published binaries yet. Once installed, a right click on a Markdown file offers
**Open with Vellum**, on Linux file managers and in the Windows Explorer.

## Use

```bash
vellum notes.md                          # open a document
vellum --export notes.pdf notes.md       # convert without opening a window (.pdf or .html)
```

| Action | Shortcut |
|---|---|
| Preview / editor | `Ctrl+E` |
| Split view | `F8` |
| Live view | `F6` |
| Command palette | `Ctrl+K` |
| Outline / folder files | `Ctrl+Shift+O` / `Ctrl+Shift+D` |
| Find / replace | `Ctrl+F` / `Ctrl+H` |
| Settings | `Ctrl+,` |

The [user guide](docs/user-guide.md) covers every feature, shortcut and setting.

The interface starts in Spanish. Switch it with **Ver → Idioma → English**, or set
`language = "en"` in the settings.

## Documentation

- [User guide](docs/user-guide.md)
- [Building on Linux](docs/building.md)
- [Building on Windows](docs/building-windows.md)
- [Architecture](docs/architecture.md)
- [Coding standards](docs/coding-standards.md)
- [Architecture decision records](docs/adr/)
- [Third-party components](THIRD_PARTY_NOTICES.md)

## Built with

C11 for the Markdown core (over [md4c](https://github.com/mity/md4c)) and C++20 for everything
else; Skia (Ganesh and Vulkan) with SkParagraph for text; SDL3 for the window and input;
[Graphviz](https://graphviz.org) for graph layout;
[MicroTeX](https://github.com/adayim/MicroTeX) for formulas; Hunspell for spelling.

## The name

*Vellum* is the fine parchment once used for manuscripts of high quality: a document rendered
with care.

## Licence

MIT, see [LICENSE](LICENSE). Bundled components keep their own licences, listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
