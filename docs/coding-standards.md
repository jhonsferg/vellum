# Coding standards

## The C/C++ border is not crossed

All Markdown parsing lives in `src/mdcore/` as plain C11, with an opaque public API in
`include/vellum/mdcore/*.h`. C++ code **never** includes those headers directly: the only entry
point is `include/vellum/mdcore.hpp`, which wraps each C resource in an RAII type (see
`vellum::mdcore::Document`).

The reason: if the C API were used all over `render`, `editor` and `ui`, every use would have to
get ownership right again (`vmd_document_free`, views that die with their document). One wrapper
means that discipline is audited in one place. If a `.cpp` file seems to need a C header, add
what is missing to `mdcore.hpp` instead.

## Licence identification

Every source file (`.c`, `.h`, `.hpp`, `.cpp`) starts with:

```
// SPDX-License-Identifier: MIT
```

Build and configuration files carry it too when their format allows comments. Documentation
files do not need it.

## Strict RAII

- **No raw `new` or `delete`** in C++. Resources are held by `std::unique_ptr`, containers or a
  dedicated RAII type.
- **Explicit ownership:** a function that takes a pointer says, by signature or documentation,
  whether it observes, borrows or takes ownership.
- In C, every `_create` or `_alloc` has a documented `_free` or `_destroy`, and the arena
  allocator releases a whole AST at once.
- The `cppcoreguidelines-owning-memory`, `-pro-type-*` and `-special-member-functions` checks of
  `.clang-tidy` enforce this.

## clang-tidy checks are promoted gradually

`.clang-tidy` starts without `WarningsAsErrors`. A check becomes an error once the whole code
base already passes it.

## Documentation

Comments are written **in English** and follow **Doxygen**. Documentation is in English too.
Interface strings are written in Spanish in the source, as translation keys, with their English
text in `src/i18n/`.

- Every header starts, after `#pragma once`, with `/** @file` and `@brief`.
- Every declaration in a header (types, functions, members, enumerators, constants) is
  documented: `/// @brief …` above it, or `///< …` at the end of a short member line.
- `@param`, `@return` and `@see` are used when name and signature are not enough; say who owns
  memory when it crosses a function.
- Inside bodies, plain `//`, only to explain **why**.
- The public C API of `mdcore` uses `/** … */` blocks.

`mkdir -p build && doxygen Doxyfile` must produce no warnings.

## Style

`.clang-format` (Google-based, C++20, 100 columns) is the only source of truth: run
`python3 scripts/format.py`. `src/mdcore/` has its own `.clang-tidy` with the checks that apply
to C11.

## Tests

An intended change of appearance updates the [reference images](building.md#reference-images).
