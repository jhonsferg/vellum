#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Next version and release notes, from the merged pull requests since the last tag.

Usage: plan.py                        prints "version=x.y.z", or "version=" for no release
       plan.py --notes FILE --repository owner/name     also writes the notes
"""

from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path

FIRST_VERSION = "0.1.0"
TITLE = re.compile(r"^(feat|fix|refactor|docs|style|chore)(!)?: (.+)$")
TEMPLATE = Path(__file__).resolve().parent.parent / "release-notes.md"


def git(*args: str) -> str:
    return subprocess.run(["git", *args], check=True, capture_output=True, text=True).stdout


def last_tag() -> str | None:
    tags = git("tag", "--list", "v*", "--merged", "HEAD", "--sort=-v:refname").split()
    return next((t for t in tags if re.fullmatch(r"v\d+\.\d+\.\d+", t)), None)


def changes(since: str | None) -> dict[str, list[str]]:
    """The releasable subjects of main's own history, by section."""
    found: dict[str, list[str]] = {"breaking": [], "features": [], "fixes": []}
    span = f"{since}..HEAD" if since else "HEAD"
    for subject in git("log", "--first-parent", "--format=%s", span).splitlines():
        match = TITLE.match(subject)
        if not match:
            continue
        kind, big, text = match.groups()
        if big:
            found["breaking"].append(text)
        elif kind == "feat":
            found["features"].append(text)
        elif kind in ("fix", "refactor", "style"):
            found["fixes"].append(text)
    return found


def next_version(tag: str | None, found: dict[str, list[str]]) -> str:
    """x.y.z after `tag`; empty when nothing asks for a release."""
    if not any(found.values()):
        return ""
    if tag is None:
        return FIRST_VERSION
    x, y, z = (int(n) for n in tag[1:].split("."))
    if found["breaking"]:
        return f"{x + 1}.0.0"
    if found["features"]:
        return f"{x}.{y + 1}.0"
    return f"{x}.{y}.{z + 1}"


def notes(version: str, found: dict[str, list[str]], first: bool, repository: str) -> str:
    text = re.sub(r"<!--.*?-->\n", "", TEMPLATE.read_text(encoding="utf-8"), flags=re.S)
    if first:
        # Everything before the first release is the program itself, not news.
        found = {"breaking": [], "features": ["First release."], "fixes": []}
    sections = []
    for section in re.split(r"(?m)^(?=## )", text):
        used = re.findall(r"\{\{(breaking|features|fixes)\}\}", section)
        if used and not found[used[0]]:
            continue
        for name in used:
            section = section.replace(f"{{{{{name}}}}}", "\n".join(f"- {c}" for c in found[name]))
        sections.append(section)
    return "".join(sections).replace("{{version}}", version).replace("{{repository}}", repository)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--notes", type=Path)
    parser.add_argument("--repository", default="")
    args = parser.parse_args()
    tag = last_tag()
    found = changes(tag)
    version = next_version(tag, found)
    if args.notes and version:
        args.notes.write_text(notes(version, found, tag is None, args.repository),
                              encoding="utf-8")
    print(f"version={version}")


if __name__ == "__main__":
    main()
