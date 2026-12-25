# ADR 0006: Syntax highlighting with a hand-written scanner

**Status:** Accepted (implemented)

## Context

Code blocks had no highlighting, and several languages were needed.

## Decision

A **hand-written scanner**, without regular expressions.

| Option | For | Against |
|---|---|---|
| Hand-written scanner | no dependencies, fast, portable | keywords written into the code |
| tree-sitter | powerful, many grammars, incremental | grammars as submodules, complex build |
| highlight.js, Prism | popular | JavaScript |
| `std::regex` | declarative | slow and limited |

A single linear pass, with keywords, strings, comments and numbers, covers most of what a
Markdown viewer needs. tree-sitter could replace it later behind the same
`SyntaxHighlighter::highlight()` interface.

## Consequences

- No dependencies and the same behaviour with every compiler.
- Adding a language means editing the code (a list of keywords and its names).
- It is not scope-aware and covers only common languages.
