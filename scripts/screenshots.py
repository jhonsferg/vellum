#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Regenerates the screenshots of docs/images from the documents in docs/demo.

Needs a vellum built with VELLUM_ENABLE_SCRIPTING and opens its window. Each
picture comes from a fresh configuration and a fresh copy of the documents, so no
user setting or file is read or written.

The status bar and the open dialog show the folder of the documents: pass
--folder to use a neutral one (on Windows, a drive made with `subst`). Its
previous content is replaced, so it must be empty or missing.

Usage: screenshots.py --exe PATH [--folder DIR] [picture ...]
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEMO = ROOT / "docs" / "demo"
IMAGES = ROOT / "docs" / "images"

# name: (document, theme, steps before the capture)
PICTURES = {
    "preview-outline": ("welcome.md", "oscuro", ["key ctrl+shift+o"]),
    "view-menu": ("welcome.md", "oscuro", ["click 235 17"]),
    "open-dialog": ("welcome.md", "claro", ["key ctrl+o"]),
    "light-theme": ("welcome.md", "claro", ["wheel -6"]),
    "editor": ("welcome.md", "oscuro", ["key ctrl+e", "key ctrl+end"]),
    "split-view": ("welcome.md", "oscuro", ["key f8"]),
    "live-view": ("live.md", "oscuro", ["key ctrl+e", "key f6", "key ctrl+end"]),
    "find-replace": ("welcome.md", "oscuro", ["key ctrl+e", "key ctrl+h", "type the"]),
    "command-palette": ("welcome.md", "oscuro", ["key ctrl+k"]),
    "diagrams": ("diagrams.md", "oscuro", []),
    "charts": ("diagrams.md", "oscuro", ["wheel -40"]),
}


def take(exe: Path, name: str, folder: Path, work: Path) -> bool:
    document, theme, steps = PICTURES[name]
    shutil.rmtree(folder, ignore_errors=True)
    shutil.copytree(DEMO, folder, dirs_exist_ok=True)

    home = work / name
    config = home / "vellum" if os.name == "nt" else home / ".config" / "vellum"
    config.mkdir(parents=True)
    (config / "config.toml").write_text(
        f'[appearance]\ntheme = "{ {"claro": "light", "oscuro": "dark"}.get(theme, theme)}"\n'
        '[general]\nlanguage = "en"\n', encoding="utf-8")

    shot = work / f"{name}.png"
    script = work / f"{name}.txt"
    lines = ["resize 1280 800", *steps, "move 1270 790", f"shot {shot.as_posix()}",
             "key escape", "quit"]  # a dialog would take the quit for itself
    script.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")

    env = dict(os.environ, VELLUM_SCRIPT=str(script), HOME=str(home), USERPROFILE=str(home),
               APPDATA=str(home), LOCALAPPDATA=str(home))
    for variable in ("XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_CACHE_HOME"):
        env.pop(variable, None)
    code = subprocess.run([str(exe), str(folder / document)], env=env, timeout=120).returncode
    ok = code == 0 and shot.exists()
    if ok:
        shutil.copy(shot, IMAGES / f"{name}.png")
    print(f"{'ok  ' if ok else 'FAIL'} {name}: exit={code}")
    return ok


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--folder", type=Path, help="where to copy the documents")
    parser.add_argument("pictures", nargs="*", choices=[*PICTURES, []])
    args = parser.parse_args()

    if args.folder and args.folder.exists() and any(args.folder.iterdir()):
        parser.error(f"{args.folder} is not empty")
    with tempfile.TemporaryDirectory(prefix="vellum-shots-") as temporary:
        work = Path(temporary)
        folder = args.folder or work / "notes"
        try:
            results = [take(args.exe.resolve(), name, folder, work)
                       for name in args.pictures or PICTURES]
        finally:
            if args.folder:
                for item in args.folder.iterdir():
                    shutil.rmtree(item) if item.is_dir() else item.unlink()
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
