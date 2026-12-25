# SPDX-License-Identifier: MIT
"""Nautilus: "Open with Vellum" in the context menu of Markdown files.

Needs the Python bindings of Nautilus (nautilus-python or python3-nautilus).
"""

import locale

from gi.repository import Gio, GObject, Nautilus

TYPES = ("text/markdown", "text/x-markdown")


class VellumMenu(GObject.GObject, Nautilus.MenuProvider):
    def get_file_items(self, *args):
        # The window comes first in older versions; the files are always last.
        files = args[-1]
        if not files or any(f.get_mime_type() not in TYPES for f in files):
            return []
        paths = [f.get_location().get_path() for f in files]
        if not all(paths):  # remote locations without a local path
            return []
        language = locale.getlocale(locale.LC_MESSAGES)[0] or ""
        label = "Abrir con Vellum" if language.startswith("es") else "Open with Vellum"
        item = Nautilus.MenuItem(name="Vellum::open", label=label, icon="vellum")
        item.connect("activate", self._open, paths)
        return [item]

    def _open(self, _item, paths):
        Gio.Subprocess.new(["vellum", *paths], Gio.SubprocessFlags.NONE)
