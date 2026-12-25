# ADR 0009: settings and state in TOML, behind one manager

**Status:** Accepted

## Context

Settings were "key = value" lines with Spanish names, parsed by hand and changed from
several places. The session and the recent files had formats of their own, all in the
settings folder. New features need somewhere to put their options and their data.

## Decision

- `config.toml`, with English keys and values, in the settings folder. `ConfigManager` is
  the only code that reads or writes it. A setting is one row of a table in `config.cpp`,
  which also gives the commented template.
- Changing a value replaces only its text, found through the source positions of the
  parser, so comments and layout survive.
- What the program remembers (session, recent files, unsaved work) goes to the state
  folder, apart from the settings and from the cache. `Storage` names every file.
- [toml++](https://github.com/marzer/tomlplusplus) 3.4.0 (MIT, header only) parses TOML,
  pinned to a commit.

## Consequences

Files written by earlier versions are converted once (`legacy.cpp`, which can be removed
when nobody is left to convert).
