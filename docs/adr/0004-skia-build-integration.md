# ADR 0004: Building Skia from CMake

**Status:** Accepted

## Context

Skia has its own build system (**GN + Ninja**), and there was no usable package of it in the
repositories at hand, nor `gn` installed. The rest of the project uses CMake, so `cmake --build`
has to produce the Skia libraries it links.

## Decision

Skia is **not a submodule** (the repository is huge); it is fetched and built as a build step:

1. `third_party/skia.version` pins the exact commit.
2. `scripts/skia/fetch_skia.py` clones it, syncs its dependencies and fetches its own `gn`.
3. `scripts/skia/build_skia.py` writes `args.gn` from `cmake/skia/args.gn.in` (so the flags are
   reviewable) and builds `skia`, `skparagraph`, `skshaper` and `skunicode` with Ninja.
4. `cmake/Skia.cmake` calls both scripts in a custom command and exposes `skia::skia`.

An explicit custom command was preferred to `ExternalProject_Add`, being easier to debug.

## Consequences

- The first build compiles all of Skia: slow and several GB of disk. Accepted.
- The same Python scripts work on Linux and Windows, where Skia needs `clang-cl`.
- Skia uses its own copies of FreeType, HarfBuzz, ICU and libpng, which favours reproducible
  builds (and identical rendering) over reusing system libraries.
- Updating Skia is a deliberate commit to the version file.
