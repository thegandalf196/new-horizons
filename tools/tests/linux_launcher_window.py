# SPDX-License-Identifier: GPL-2.0-or-later
"""Load the real window methods for display-free launcher state tests."""
import sys
from types import SimpleNamespace
from unittest.mock import patch


def launcher_window():
    try:
        import gi
        gi.require_version('Gtk', '4.0')
    except (ImportError, ValueError):
        # These tests call unbound handlers on explicit widget doubles.
        # Supply only their base classes and main-loop dispatch. Loading
        # the launcher itself must still surface any broken imports.
        gtk = SimpleNamespace(ApplicationWindow=object, Window=object)
        glib = SimpleNamespace(idle_add=lambda callback, *args: callback(*args))
        repository = SimpleNamespace(Gio=None, Gtk=gtk, GLib=glib)
        modules = {'gi': SimpleNamespace(require_version=lambda name, version: None),
                   'gi.repository': repository}
        with patch.dict(sys.modules, modules):
            import PortableLauncherWindow as desktop
    else:
        import PortableLauncherWindow as desktop
    return desktop
