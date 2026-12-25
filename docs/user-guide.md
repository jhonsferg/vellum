# vellum user guide

Menu names are given in English. The interface starts in Spanish; change it with
**Ver → Idioma → English** or with `language = "en"` in the [settings](#settings).

## Contents

- [The window](#the-window)
- [Opening and saving](#opening-and-saving)
- [Reading](#reading)
- [Editing](#editing)
- [Split view](#split-view)
- [Live view](#live-view)
- [Finding things](#finding-things)
- [Code, formulas and diagrams](#code-formulas-and-diagrams)
- [Images](#images)
- [Spell checking](#spell-checking)
- [Export and print](#export-and-print)
- [Settings](#settings)
- [Keyboard shortcuts](#keyboard-shortcuts)

## The window

![Preview with the outline panel](images/preview-outline.png)

From top to bottom: the menu bar, the toolbar (side panel, open, print, export, find, zoom,
theme, reading mode and the **Preview / Split / Editor** switch), the tabs, the document and the
status bar with the path, the word count and the reading time.

vellum opens maximized the first time and remembers whether you left it that way, along with the
size of the normal window. On Wayland the desktop, not vellum, decides where the window appears.

Menus work with the mouse or with the arrow keys and `Enter`. A right click offers the actions
that apply to the document or to the tab under the pointer.

![The View menu](images/view-menu.png)

## Opening and saving

Open a file from the command line, with `Ctrl+O`, from **File → Recent**, or by dropping it onto
the window. The dialog is drawn by vellum: type to filter the list, or type a path. On Windows, going up
from the root of a drive lists the drives.

![The open dialog](images/open-dialog.png)

- `Ctrl+S` saves; `Ctrl+Shift+S` saves under another name.
- **File → Auto save** saves shortly after you stop typing. It does not overwrite a file that
  changed on disk.
- Unsaved work is copied aside every couple of seconds and offered back after an unexpected exit.
- Open tabs, reading positions, window size, zoom and view modes are restored on the next run.
- `Ctrl+Shift+T` reopens a closed tab.

### From the file manager (Linux)

After installing, a right click on a Markdown file offers **Open with Vellum**:

![The entry in the context menu of GNOME Files](images/context-menu-linux.png)

| File manager | Desktop | Notes |
|---|---|---|
| Dolphin | KDE Plasma | At the top level of the menu |
| Nemo | Cinnamon | |
| Files (Nautilus) | GNOME, Budgie | Needs `nautilus-python` (`python3-nautilus` on Debian) |
| Caja | MATE | Needs `python-caja` (`python3-caja`) |
| Thunar | Xfce | Run `vellum-thunar-action` once per user, then `thunar -q` |
| PCManFM, PCManFM-Qt | LXDE, LXQt | |

The entry appears for `.md`, `.markdown`, `.mdown` and `.mkd` files and opens every selected one.
The default program for those files is not changed. `vellum-thunar-action --remove` takes the
Xfce entry out again.

### From the file explorer (Windows)

The installer adds **Open with Vellum** to the context menu of the same four kinds of file (the
portable zip does not). On Windows 11 it is under **Show more options**.

## Reading

The text is centred in a column 860 pixels wide (`ancho_lectura` changes it; `0` uses the whole
window).

- **Outline** (`Ctrl+Shift+O`): the headings of the document; click one to jump to it.
- **Folder files** (`Ctrl+Shift+D`): the Markdown files and subfolders next to the document.
- **Reading mode** (`F11`): full screen, without bars. `Esc` leaves it.
- **Zoom:** `Ctrl++`, `Ctrl+-`, `Ctrl+0`.
- **Theme:** light, dark, or following the system (**View → Theme**). **View → Serif font** reads
  with a serif typeface.

![Light theme](images/light-theme.png)

**Links.** A link to another Markdown or text file opens in a tab, at its `#section` if it has
one; `Alt+←` and `Alt+→` go back and forward. Web and e-mail links open in your browser or mail
client. A document cannot run programs: only a list of passive file types is handed to other
applications.

## Editing

`Ctrl+E` switches between the preview and the editor.

![The editor](images/editor.png)

The editor numbers the lines, highlights the current one and colours both the Markdown and the
code inside fences.

- **Format** menu: bold (`Ctrl+B`), italic (`Ctrl+I`), inline code, headings, lists, task boxes
  and quotes.
- **Insert** menu: links (`Ctrl+Shift+L`), images, tables, code blocks, formulas and diagrams.
- `Enter` continues a list; `Shift+Enter` breaks the line without continuing it.
- `Tab` and `Shift+Tab` indent and unindent.
- In a table, `Tab` and `Shift+Tab` move between cells (the last one adds a row), and
  **Format → Table** adds, removes and aligns rows and columns.
- Double click selects a word, triple click a line. `Ctrl+←` / `Ctrl+→` move by words.
- **Focus mode** (`F7`) dims everything but the current paragraph.
- **Typewriter mode** (`F9`) keeps the line you write in the middle of the window.
- **Edit → Copy as HTML** puts the content on the clipboard as HTML.

## Split view

`F8` shows the editor and the preview side by side. The preview updates when you pause, and the
two scroll together.

![Split view](images/split-view.png)

## Live view

`F6` (**View → Live editing**) shows the document formatted inside the editor. Markers appear
only on the line with the cursor, so you always edit the real Markdown: the file is never
rewritten in another style.

![Live view](images/live-view.png)

- Headings, emphasis, code, links, common inline HTML, images and formulas are shown formatted.
- Bullets replace dashes; task boxes can be ticked with a click; wrapped list items hang under
  their text.
- Code blocks hide their fences and are still edited line by line.
- Tables, images on their own line, `$$` formulas and diagrams are drawn, and open as source when
  the cursor enters them.

Not yet shown formatted: HTML `<img>` and reference-style images between text, and formatting
that starts on one line and ends on another.

## Finding things

`Ctrl+F` finds, `Ctrl+H` replaces, `F3` and `Shift+F3` go to the next and previous match.

![Find and replace](images/find-replace.png)

`Ctrl+Shift+F` searches all the documents of the folder.

The **command palette** (`Ctrl+K`) reaches commands, headings, open tabs and recent files by
typing part of their name.

![Command palette](images/command-palette.png)

## Code, formulas and diagrams

Fenced code is highlighted for C, C++, Python, Rust, JavaScript, TypeScript, Go, Java, shell,
JSON, Lua, SQL, YAML, TOML and INI, among others.

Formulas use LaTeX syntax: `$…$` inline, `$$…$$` or a ` ```math ` block on their own.

Diagrams need no external program. What vellum does not understand is shown as code.

| Block | Kinds |
|---|---|
| `mermaid` | flowchart, sequence, class, state, entity-relationship, Gantt, pie, mind map |
| `plantuml` | sequence, class (with packages), activity |
| `dot` | Graphviz graphs |

Double click a diagram to enlarge it; the wheel zooms, dragging moves it and `Esc` closes it.

![Formulas, flowchart and sequence diagram](images/diagrams.png)

![Pie chart and class diagram](images/charts.png)

## Images

Local paths are relative to the document. Remote images are downloaded in the background; turn
them off with **View → Remote images** or `remote_images = false`.

In the editor you can paste an image from the clipboard (it is saved in an `imagenes/` folder
next to the document, which must have been saved first) or drop an image file onto the text.

## Spell checking

**Tools → Spell checker** underlines mistakes in the editor; a right click on a word offers
suggestions. Code, addresses and formulas are not checked.

Included: Spanish, English, French, German, Portuguese, Italian, Russian, Arabic, Hindi, Bengali
and Indonesian. Add others as Hunspell files in `~/.config/vellum/dictionaries/<code>/`
(`%APPDATA%\vellum\dictionaries\<code>\` on Windows).

## Export and print

| Action | How |
|---|---|
| PDF | **File → Export to PDF** (`Ctrl+Shift+E`): A4, light theme, links preserved |
| HTML | **File → Export to HTML**: one file, diagrams and formulas as SVG, local images embedded, no scripts |
| Print | **File → Print** (`Ctrl+P`): opens the PDF in your system viewer |
| No window | `vellum --export out.pdf notes.md` or `vellum --export out.html notes.md` |

## Settings

`Ctrl+,` opens `~/.config/vellum/config.toml` (`%APPDATA%\vellum\config.toml` on Windows);
changes apply when you save it. It is [TOML](https://toml.io), and the menus change only the
value concerned: your comments stay. A value that is not understood keeps its default, and a
file that is not valid TOML changes nothing until it is fixed.

| Table | Key | Meaning | Values (default first) |
|---|---|---|---|
| `appearance` | `theme` | theme | `"system"`, `"light"`, `"dark"` |
| `appearance` | `font` | text font | a family name (`"sans-serif"`) |
| `appearance` | `monospace_font` | code font | a family name (`"monospace"`) |
| `appearance` | `font_size` | font size | `16` (8 to 48) |
| `appearance` | `line_height` | line height | `1.55` (1 to 3) |
| `appearance` | `margin` | side margin | `24` (8 to 400) |
| `appearance` | `reading_width` | maximum text width | `860`; `0` uses the window |
| `editor` | `autosave` | auto save | `false`, `true` |
| `editor` | `spelling` | spell checker | `"off"`, or a language code such as `"es"`, `"en"` |
| `general` | `language` | interface language | `"es"`, `"en"`, `"system"` |
| `network` | `remote_images` | download remote images | `true`, `false` |

```toml
[appearance]
theme = "dark"
font_size = 17

[editor]
spelling = "en"

[general]
language = "en"
```

What vellum remembers is kept apart from the settings, in `~/.local/state/vellum`
(`%LOCALAPPDATA%\vellum\state` on Windows): the session, the recent files and the copies of
unsaved work. Words added to the spell checker are in `dictionary.txt`, beside the settings.
Files from an earlier version are converted on the first run, and the old settings stay as
`config.old`.

The bundled fonts are Inter, JetBrains Mono, Source Serif 4, Noto Color Emoji and Noto Sans for
other scripts, so documents look the same on every system.

## Keyboard shortcuts

| Action | Shortcut |
|---|---|
| New, open, save, save as | `Ctrl+N`, `Ctrl+O`, `Ctrl+S`, `Ctrl+Shift+S` |
| Close tab, reopen, quit | `Ctrl+W`, `Ctrl+Shift+T`, `Ctrl+Q` |
| Next / previous tab | `Ctrl+Tab` / `Ctrl+Shift+Tab` |
| Undo, redo | `Ctrl+Z`, `Ctrl+Y` |
| Cut, copy, paste, select all | `Ctrl+X`, `Ctrl+C`, `Ctrl+V`, `Ctrl+A` |
| Preview / editor | `Ctrl+E` |
| Split view, live view | `F8`, `F6` |
| Focus, typewriter, reading mode | `F7`, `F9`, `F11` |
| Find, replace, next, previous | `Ctrl+F`, `Ctrl+H`, `F3`, `Shift+F3` |
| Search the folder | `Ctrl+Shift+F` |
| Command palette | `Ctrl+K` |
| Outline, folder files | `Ctrl+Shift+O`, `Ctrl+Shift+D` |
| Back, forward | `Alt+←`, `Alt+→` |
| Bold, italic, link | `Ctrl+B`, `Ctrl+I`, `Ctrl+Shift+L` |
| Start, end of document | `Ctrl+Home`, `Ctrl+End` |
| Delete a word | `Ctrl+Backspace`, `Ctrl+Delete` |
| Zoom in, out, reset | `Ctrl++`, `Ctrl+-`, `Ctrl+0` |
| Export to PDF, print | `Ctrl+Shift+E`, `Ctrl+P` |
| Settings | `Ctrl+,` |
