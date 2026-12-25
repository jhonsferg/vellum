# Welcome to vellum

A **native** Markdown viewer and editor. Everything inside the window is drawn
on the GPU: no web engine, no toolkit, no external programs.

![license](img/licencia.svg) ![version](img/version.svg) ![status](img/estado.svg)

## What it reads

- CommonMark and GitHub extensions: tables, ~~strikethrough~~, task lists
- Footnotes[^1], alerts, emoji :rocket: and `inline code`
  - Nested lists, with *emphasis* and [links](https://example.org)
- [x] Syntax highlighting
- [ ] Your next document

> [!NOTE]
> Alerts are drawn with their own colour and icon.

> [!WARNING]
> Remote images can be turned off in the settings.

## A table

| Feature        | Shortcut | Where      |
|----------------|:--------:|------------|
| Split view     |   `F8`   | View menu  |
| Live view      |   `F6`   | View menu  |
| Command palette| `Ctrl+K` | Go menu    |

## Code

```cpp
// Fibonacci, computed at compile time
constexpr unsigned fibonacci(unsigned n) {
    return n < 2 ? n : fibonacci(n - 1) + fibonacci(n - 2);
}

static_assert(fibonacci(10) == 55, "arithmetic still works");
```

```python
def greet(name: str) -> str:
    return f"Hello, {name}!"  # a friendly function
```

[^1]: Footnotes are collected at the end, with a way back.
