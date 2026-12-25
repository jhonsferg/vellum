#!/bin/bash
# Builds and installs vellum in /usr/local (binary, icon, menu entry, resources).
# On Arch the package is preferable: cd packaging/arch && makepkg -si
set -euo pipefail
cd "$(dirname "$0")"

cmake --preset release
cmake --build build/release
sudo cmake --install build/release --component vellum --prefix /usr/local
# So that the desktop notices the new menu entry and file types.
if command -v update-mime-database >/dev/null; then sudo update-mime-database /usr/local/share/mime; fi
if command -v update-desktop-database >/dev/null; then sudo update-desktop-database /usr/local/share/applications; fi
# The Python extensions of Caja are only read from /usr/share.
if [ -d /usr/share/caja-python ]; then
  sudo install -Dm644 packaging/linux/caja-vellum.py /usr/share/caja-python/extensions/caja-vellum.py
fi
# Thunar keeps its context menu per user: add the entry only if Thunar is here.
if command -v thunar >/dev/null; then /usr/local/bin/vellum-thunar-action; fi
echo "Listo. Ejecuta: vellum [archivo.md]"
