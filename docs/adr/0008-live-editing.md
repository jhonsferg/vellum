# ADR 0008: editing formatted text as a live view of the source

**Status:** Accepted (**View → Live editing**, `F6`)

## Context

Editing on the formatted text could be done three ways:

1. **A live view over the editor:** Markdown remains the document; on lines without the cursor
   the markers are hidden and the format applied.
2. **Editing on the preview:** needs to know which source bytes each letter comes from, which
   md4c does not give directly.
3. **A rich text tree written back as Markdown:** rewrites the file its own way and loses the
   author's style.

## Decision

The first. It cannot alter the file, it reuses the selection, undo, search and spell checking of
the editor, and it is little code: `render/live_preview.{h,cpp}` decides what is hidden and
translates positions, and `DocumentRenderer` applies it.

## What it does

- Nested emphasis, strikethrough, inline code and links; headings at their size.
- Bullets, task boxes (ticked with a click), quotes with a bar and separators.
- Tables, images alone on their line, `$$` formulas and diagrams are drawn by the preview
  layout and open whole when the cursor enters them.
- Images and formulas between text (also `<img>` and images by reference), links by reference,
  `<>` addresses and the commonest inline HTML. What cannot be drawn stays as written.
- Emphasis, links and inline HTML that start on one line and end on another: each paragraph is
  read as a whole and the result split back into its lines.
- Code blocks, fenced (without their fences) or indented, on their background; they are edited
  line by line.
- Blocks inside quotes and lists.
- Wrapped rows of a list item hang under its text.

## Still missing

- An image cut in two by a line break stays as written.
- Paragraphs over 16 KB are read line by line.
