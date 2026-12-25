# ADR 0002: Markdown parser: md4c, not cmark-gfm

**Status:** Accepted

## Context

`mdcore` (plain C11) has to parse CommonMark plus the relevant GitHub extensions (tables,
strikethrough, task lists, autolinks). The candidates were `md4c`, `cmark-gfm` and a parser of
our own.

## Decision

**md4c**, as a git submodule in `third_party/md4c/`.

## Consequences

- md4c is plain C, a push parser with callbacks: fast, small and compliant.
- `mdcore` builds **its own** arena-allocated, immutable AST from those callbacks, in the exact
  shape the renderer needs, with no translation layer between two trees.
- `cmark-gfm` is heavier (its own AST and extension system) and was maintained more slowly.
- Writing a parser was ruled out: CommonMark has too many edge cases to be worth repeating.
- md4c is only visible to the rest of the application through `mdcore.hpp`.
- It is added with `add_subdirectory`, without the HTML targets. The build compiles a patched
  copy that fixes a double free when memory runs out.
