#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Clones or updates third_party/skia to the commit in third_party/skia.version.

Idempotent: if the checkout is already at the right commit nothing is repeated.
It depends on nothing outside the standard library.
"""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SKIA_VERSION_FILE = REPO_ROOT / "third_party" / "skia.version"
SKIA_DIR = REPO_ROOT / "third_party" / "skia"
SKIA_REMOTE = "https://skia.googlesource.com/skia.git"


def run(args: list[str], cwd: Path) -> None:
    subprocess.run(args, cwd=cwd, check=True)


def read_pinned_commit() -> str:
    if not SKIA_VERSION_FILE.exists():
        raise RuntimeError(f"No existe {SKIA_VERSION_FILE}")
    for line in SKIA_VERSION_FILE.read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            return line
    raise RuntimeError(f"{SKIA_VERSION_FILE} no contiene un commit (solo comentarios/vacío)")


def current_commit() -> str | None:
    if not (SKIA_DIR / ".git").exists():
        return None
    result = subprocess.run(
        ["git", "rev-parse", "HEAD"], cwd=SKIA_DIR, check=True, capture_output=True, text=True
    )
    return result.stdout.strip()


def main() -> int:
    pinned = read_pinned_commit()

    if not (SKIA_DIR / ".git").exists():
        # cmake/Skia.cmake pre-creates the empty include subdirectories
        # (third_party/skia/modules/.../include) so that CMake's validation of
        # INTERFACE_INCLUDE_DIRECTORIES does not fail before Skia exists. `git clone`
        # refuses to clone into a non-empty directory, so if SKIA_DIR exists but is not a
        # git repository yet, it is assumed to hold only those placeholders and is
        # cleaned before cloning.
        if SKIA_DIR.exists():
            shutil.rmtree(SKIA_DIR)
        print(f"[fetch_skia] Clonando Skia en {SKIA_DIR} (repo completo, puede tardar)...")
        SKIA_DIR.parent.mkdir(parents=True, exist_ok=True)
        run(["git", "clone", SKIA_REMOTE, str(SKIA_DIR)], cwd=SKIA_DIR.parent)

    if current_commit() != pinned:
        print(f"[fetch_skia] Haciendo checkout al commit fijado {pinned}...")
        run(["git", "fetch", "origin", pinned], cwd=SKIA_DIR)
        run(["git", "checkout", pinned], cwd=SKIA_DIR)
    else:
        print(f"[fetch_skia] Ya está en el commit fijado {pinned}, sin cambios.")

    print("[fetch_skia] Sincronizando dependencias de terceros (git-sync-deps)...")
    run([sys.executable, "tools/git-sync-deps"], cwd=SKIA_DIR)

    print("[fetch_skia] Obteniendo binario de gn vendorizado (bin/fetch-gn)...")
    run([sys.executable, "bin/fetch-gn"], cwd=SKIA_DIR)

    print("[fetch_skia] Listo.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as exc:
        print(f"[fetch_skia] Falló el comando {exc.cmd} (código {exc.returncode})", file=sys.stderr)
        sys.exit(exc.returncode or 1)
    except RuntimeError as exc:
        print(f"[fetch_skia] Error: {exc}", file=sys.stderr)
        sys.exit(1)
