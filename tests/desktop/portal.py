#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Stands in for the desktop: its file dialog always chooses FILE, and its colours are light.

Usage: portal.py FILE LOG [SECONDS]     SECONDS: how long each answer about the colours takes
"""
import sys
import time

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

NAME, REQUEST = "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop/request/chobi/1"


class Request(dbus.service.Object):
    @dbus.service.signal("org.freedesktop.portal.Request", signature="ua{sv}")
    def Response(self, response, results):
        pass


class Portal(dbus.service.Object):
    @dbus.service.method("org.freedesktop.portal.FileChooser", in_signature="ssa{sv}", out_signature="o")
    def OpenFile(self, parent, title, options):
        with open(sys.argv[2], "a", encoding="utf8") as log:
            log.write(f"{title}\n")
        files = dbus.Array([GLib.filename_to_uri(sys.argv[1])], signature="s")
        GLib.timeout_add(500, lambda: request.Response(0, {"uris": files}))
        return dbus.ObjectPath(REQUEST)

    @dbus.service.method("org.freedesktop.portal.Settings", in_signature="as", out_signature="a{sa{sv}}")
    def ReadAll(self, groups):
        time.sleep(float(sys.argv[3]) if len(sys.argv) > 3 else 0)  # one question after the other
        return {"org.freedesktop.appearance": {"color-scheme": dbus.UInt32(0)}}

    @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ss", out_signature="v")
    def Get(self, interface, name):
        return dbus.UInt32(4)


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
request = Request(bus, REQUEST)
portal = Portal(bus, "/org/freedesktop/portal/desktop")
owned = dbus.service.BusName(NAME, bus)
GLib.MainLoop().run()
