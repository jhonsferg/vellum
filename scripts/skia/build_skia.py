#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generates args.gn from the template and builds Skia with gn + ninja.

Usage: build_skia.py --config dev|release
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SKIA_DIR = REPO_ROOT / "third_party" / "skia"
ARGS_GN_TEMPLATE = REPO_ROOT / "cmake" / "skia" / "args.gn.in"

# SkParagraph depends on SkShaper and SkUnicode for text shaping through
# HarfBuzz: they are not part of the plain "skia" target.
NINJA_TARGETS = [
    "skia",
    "modules/skparagraph",
    "modules/skshaper",
    "modules/skunicode",
    "modules/skresources",
    "modules/svg",
]


def run(args: list[str], cwd: Path, env: dict[str, str] | None = None) -> None:
    subprocess.run(args, cwd=cwd, env=env, check=True)


def ninja_env(out_dir: Path) -> dict[str, str] | None:
    """Environment in which Skia's build commands find "python3" on Windows."""
    if sys.platform != "win32":
        return None
    # Its toolchain calls "python3" by name, which Windows installations do not
    # provide: put one in front of PATH that runs this interpreter.
    shim = out_dir / "shim"
    shim.mkdir(exist_ok=True)
    (shim / "python3.cmd").write_text(f'@"{sys.executable}" %*\n', encoding="oem")
    return {**os.environ, "PATH": f"{shim}{os.pathsep}{os.environ['PATH']}"}


def render_args_gn(out_dir: Path) -> None:
    if not ARGS_GN_TEMPLATE.exists():
        raise RuntimeError(f"No existe la plantilla {ARGS_GN_TEMPLATE}")
    out_dir.mkdir(parents=True, exist_ok=True)
    args = ARGS_GN_TEMPLATE.read_text()
    if sys.platform == "win32":
        args += ARGS_GN_TEMPLATE.with_name("args.windows.gn.in").read_text()
        # Skia's own search misses recent Visual Studio releases and can settle on
        # another product's folder. vcvars64.bat names the right one.
        vc_dir = os.environ.get("VCINSTALLDIR")
        if vc_dir:
            args += f'win_vc = "{Path(vc_dir).as_posix()}"\n'
    (out_dir / "args.gn").write_text(args)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", choices=["dev", "release"], default="dev")
    args = parser.parse_args()

    if not SKIA_DIR.exists():
        raise RuntimeError(f"{SKIA_DIR} no existe — ejecuta fetch_skia.py primero")

    out_dir = SKIA_DIR / "out" / args.config
    print(f"[build_skia] Renderizando args.gn en {out_dir}...")
    render_args_gn(out_dir)

    gn_bin = SKIA_DIR / "bin" / ("gn.exe" if sys.platform == "win32" else "gn")
    if not gn_bin.exists():
        raise RuntimeError(f"No se encontró {gn_bin} — ejecuta fetch_skia.py primero (bin/fetch-gn)")

    print(f"[build_skia] gn gen out/{args.config}...")
    # Skia's .gn file asks for "python3", which Windows installations do not provide.
    run([str(gn_bin), "gen", f"out/{args.config}", f"--script-executable={sys.executable}"],
        cwd=SKIA_DIR)

    print(f"[build_skia] ninja -C out/{args.config} {' '.join(NINJA_TARGETS)}...")
    run(["ninja", "-C", f"out/{args.config}", *NINJA_TARGETS], cwd=SKIA_DIR,
        env=ninja_env(out_dir))

    print("[build_skia] Listo.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as exc:
        print(f"[build_skia] Falló el comando {exc.cmd} (código {exc.returncode})", file=sys.stderr)
        sys.exit(exc.returncode or 1)
    except RuntimeError as exc:
        print(f"[build_skia] Error: {exc}", file=sys.stderr)
        sys.exit(1)
