#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Applies (or checks) clang-format on src/, include/ and tests/.

Usage:
  format.py            # formats in place
  format.py --check    # only reports which files would change, without touching them
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
SEARCH_DIRS = ["src", "include", "tests"]
EXTENSIONS = {".c", ".h", ".cpp", ".hpp"}


def collect_files() -> list[Path]:
    files: list[Path] = []
    for rel in SEARCH_DIRS:
        base = REPO_ROOT / rel
        if not base.exists():
            continue
        for path in base.rglob("*"):
            if path.suffix in EXTENSIONS and path.is_file():
                files.append(path)
    return sorted(files)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="No modifica archivos, solo verifica")
    args = parser.parse_args()

    files = collect_files()
    if not files:
        print("[format] No se encontraron archivos .c/.h/.cpp/.hpp en src/, include/, tests/.")
        return 0

    if args.check:
        failed: list[Path] = []
        for f in files:
            result = subprocess.run(
                ["clang-format", "--dry-run", "--Werror", str(f)],
                capture_output=True,
                text=True,
            )
            if result.returncode != 0:
                failed.append(f)
        if failed:
            print("[format] Archivos que no cumplen .clang-format:")
            for f in failed:
                print(f"  - {f.relative_to(REPO_ROOT)}")
            return 1
        print(f"[format] OK — {len(files)} archivos cumplen .clang-format.")
        return 0

    subprocess.run(["clang-format", "-i", *[str(f) for f in files]], check=True)
    print(f"[format] Formateados {len(files)} archivos.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
