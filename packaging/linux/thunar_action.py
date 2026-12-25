#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Adds (or removes) "Open with Vellum" to the context menu of Thunar (Xfce).

Thunar keeps custom actions in one file per user and has no folder for programs
to drop theirs, so this runs once per user, without root. The other actions of
that file are kept. Restart Thunar afterwards (thunar -q).

Usage: vellum-thunar-action [--remove]
"""

from __future__ import annotations

import os
import shutil
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ID = "vellum-open"
LANG = "{http://www.w3.org/XML/1998/namespace}lang"


def user_file() -> Path:
    base = os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config"
    return Path(base) / "Thunar" / "uca.xml"


def system_file() -> Path | None:
    for base in (os.environ.get("XDG_CONFIG_DIRS") or "/etc/xdg").split(":"):
        path = Path(base) / "Thunar" / "uca.xml"
        if path.is_file():
            return path
    return None


def action() -> ET.Element:
    element = ET.Element("action")

    def add(tag: str, text: str = "", language: str = "") -> None:
        child = ET.SubElement(element, tag)
        if text:
            child.text = text
        if language:
            child.set(LANG, language)

    add("icon", "vellum")
    add("name", "Open with Vellum")
    add("name", "Abrir con Vellum", "es")
    add("unique-id", ID)
    add("command", "vellum %F")
    add("description", "Open the Markdown document in vellum")
    add("description", "Abrir el documento Markdown en vellum", "es")
    add("patterns", "*.md;*.markdown;*.mdown;*.mkd")
    add("text-files")
    add("other-files")
    return element


def main() -> int:
    if sys.argv[1:] not in ([], ["--remove"]):
        print(__doc__, file=sys.stderr)
        return 2
    remove = bool(sys.argv[1:])
    path = user_file()
    # A first user file replaces the system one, so it starts as a copy of it.
    source = path if path.is_file() else system_file()
    if remove and not path.is_file():
        return 0
    try:
        root = ET.parse(source).getroot() if source else ET.Element("actions")
    except ET.ParseError as error:
        print(f"{source} is not valid XML, left untouched: {error}", file=sys.stderr)
        return 1
    for old in root.findall("action"):
        if old.findtext("unique-id") == ID:
            root.remove(old)
    if not remove:
        root.append(action())
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file():
        shutil.copy2(path, path.with_suffix(".xml.bak"))
    ET.indent(root)
    ET.ElementTree(root).write(path, encoding="UTF-8", xml_declaration=True)
    print(f"{'Removed from' if remove else 'Added to'} {path}. Restart Thunar: thunar -q")
    return 0


if __name__ == "__main__":
    sys.exit(main())
