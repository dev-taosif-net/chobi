# SPDX-License-Identifier: GPL-3.0-or-later
"""A GNOME Shell without a screen, and hands to use it with: real windows, clicks and keys."""
import json
import os
import shutil
import socket
import subprocess
import tempfile
import time

import dbus

RUN = tempfile.mkdtemp(prefix="chobi-desktop-")
BUS = f"unix:path={RUN}/bus"
ENV = {**os.environ, "XDG_RUNTIME_DIR": RUN, "DBUS_SESSION_BUS_ADDRESS": BUS, "HOME": f"{RUN}/home",
       "XDG_SESSION_TYPE": "wayland", "LIBGL_ALWAYS_SOFTWARE": "1", "LANG": "C.UTF-8", "NO_AT_BRIDGE": "1",
       "GDK_BACKEND": "wayland"}
for name in ("QT_QPA_PLATFORM", "DISPLAY", "WAYLAND_DISPLAY", "XDG_DATA_HOME", "XDG_CONFIG_HOME"):
    ENV.pop(name, None)
LEFT, RIGHT = 1, 3


class Shell:
    """Starts the desktop. Needs the rights of root: a system bus and X11's socket folder."""

    def __init__(self, width=1280, height=800):
        self.processes = []
        os.makedirs(ENV["HOME"], exist_ok=True)
        os.makedirs("/tmp/.X11-unix", exist_ok=True)
        os.chmod("/tmp/.X11-unix", 0o1777)
        os.makedirs("/run/dbus", exist_ok=True)
        if not answers("/run/dbus/system_bus_socket"):
            for left in ("system_bus_socket", "pid"):  # by one that is gone
                if os.path.exists(f"/run/dbus/{left}"):
                    os.remove(f"/run/dbus/{left}")
            subprocess.run(["dbus-daemon", "--system", "--fork"], check=True)
        self._spawn(["dbus-daemon", "--session", "--nofork", f"--address={BUS}"], "bus")
        self._spawn(["python3", "-m", "dbusmock", "--system", "--template", "logind"], "logind")
        wait(lambda: os.path.exists(f"{RUN}/bus"), 10, "the session bus")
        # Ubuntu's own dock and panel, where they are installed.
        ubuntu = os.path.exists("/usr/share/gnome-shell/modes/ubuntu.json")
        ENV["XDG_CURRENT_DESKTOP"] = "ubuntu:GNOME" if ubuntu else "GNOME"
        time.sleep(1)
        self._spawn(["gnome-shell", "--headless", "--wayland", "--unsafe-mode", "--virtual-monitor",
                     f"{width}x{height}", "--wayland-display", "wayland-chobi"]
                    + (["--mode=ubuntu"] if ubuntu else []), "shell")
        os.environ.update(DBUS_SESSION_BUS_ADDRESS=BUS)
        self.bus = dbus.bus.BusConnection(BUS)
        # Nothing may touch the shell before its own start is over: it would get stuck.
        wait(lambda: self.js("Main.layoutManager._startingUp") is False, 40, "GNOME Shell")
        ENV["WAYLAND_DISPLAY"] = "wayland-chobi"
        self.x11 = {"DISPLAY": self.js("imports.gi.GLib.getenv('DISPLAY')") or ":0"}
        for name in os.listdir(RUN):
            if name.startswith(".mutter-Xwaylandauth"):
                self.x11["XAUTHORITY"] = f"{RUN}/{name}"
        ENV.update(self.x11)
        self.js("""const C = imports.gi.Clutter, seat = C.get_default_backend().get_default_seat();
            global.testPointer = seat.create_virtual_device(C.InputDeviceType.POINTER_DEVICE);
            global.testKeys = seat.create_virtual_device(C.InputDeviceType.KEYBOARD_DEVICE);
            global.testTouch = seat.create_virtual_device(C.InputDeviceType.TOUCHSCREEN_DEVICE); 1""")
        # A notification of the shell's own under the mouse would take the keys.
        self.js("Main.messageTray.bannerBlocked = true; 1")
        # The mouse starts in the corner that opens the overview, which would take the first click.
        self.move(width - 80, height - 100)
        time.sleep(1)
        self.calm()

    def _spawn(self, command, log):
        self.processes.append(subprocess.Popen(command, env=ENV, stdout=open(f"{RUN}/{log}.log", "wb"),
                                               stderr=subprocess.STDOUT))

    def stop(self):
        for process in reversed(self.processes):
            process.kill()
            process.wait()
        shutil.rmtree(RUN, ignore_errors=True)

    def js(self, code):
        """Runs code inside the shell; None while it doesn't answer."""
        try:
            shell = dbus.Interface(self.bus.get_object("org.gnome.Shell", "/org/gnome/Shell"),
                                   "org.gnome.Shell")
            done, result = shell.Eval(code)
        except dbus.DBusException:
            return None
        if not done:
            raise RuntimeError(f"{code}: {result}")
        return json.loads(result) if result else None

    def calm(self):
        """No overview and no menu of the desktop's own."""
        self.js("Main.overview.hide(); Main.panel.closeCalendar(); Main.panel.closeQuickSettings(); 1")
        wait(lambda: self.js("!Main.overview.visible && Main.modalCount == 0"), 10, "the overview to close")

    # Windows
    def windows(self, pid=None):
        every = self.js("""global.get_window_actors().map(actor => {
            const w = actor.meta_window, r = w.get_frame_rect();
            return {title: w.title, type: w.window_type, app: w.wm_class, x: r.x, y: r.y, w: r.width,
                    h: r.height, pid: w.get_pid(), focus: w.has_focus(), minimized: w.minimized,
                    fullscreen: w.is_fullscreen(), above: w.is_above(), x11: w.get_client_type() == 1}})""")
        return [w for w in every if pid is None or w["pid"] == pid]

    def window(self, pid):
        return next((w for w in self.windows(pid) if w["type"] == 0), None)

    def menus(self, pid):
        return [w for w in self.windows(pid) if w["type"] not in (0, 3, 4)]

    def dialogs(self, pid):
        return [w for w in self.windows(pid) if w["type"] in (3, 4)]

    def on(self, pid, action):
        self.js("global.get_window_actors().map(a => a.meta_window).filter(w => w.get_pid() == "
                f"{pid} && w.window_type == 0).forEach(w => {{ {action} }}); 1")

    def place(self, pid, x, y, w, h):
        self.on(pid, "w.unmaximize.length ? w.unmaximize(3) : w.unmaximize();")
        time.sleep(.3)

        def there():  # a window that is still busy with its start forgets the first request
            self.on(pid, f"w.move_resize_frame(true, {x}, {y}, {w}, {h});")
            time.sleep(.4)
            now = self.window(pid)
            return (now["x"], now["y"], now["w"], now["h"]) == (x, y, w, h)

        wait(there, 5, "the window to move")

    def maximize(self, pid):
        self.on(pid, "w.maximize.length ? w.maximize(3) : w.maximize();")
        time.sleep(.8)

    def focus(self, pid):
        self.on(pid, "w.activate(global.get_current_time());")
        wait(lambda: self.window(pid)["focus"], 5, "the focus")

    # Hands
    def move(self, x, y):
        self.js(f"global.testPointer.notify_absolute_motion(imports.gi.GLib.get_monotonic_time(), {x}, {y}); 1")
        time.sleep(.04)

    def click(self, x, y, button=LEFT, hold=80):
        """The shell times the click itself, so that `hold` milliseconds are exactly that."""
        self.move(x - 3, y)
        self.move(x, y)
        at = "imports.gi.GLib.get_monotonic_time()"
        if hold == 0:
            self.js(f"(t => {{ global.testPointer.notify_button(t, {button}, 1); "
                    f"global.testPointer.notify_button(t + 1000, {button}, 0); }})({at}); 1")
        else:
            self.js(f"global.testPointer.notify_button({at}, {button}, 1); imports.gi.GLib.timeout_add(0, {hold}, "
                    f"() => {{ global.testPointer.notify_button({at}, {button}, 0); return false; }}); 1")
        time.sleep(hold / 1000)

    def tap(self, x, y, hold=60):
        """On a touch screen."""
        at = "imports.gi.GLib.get_monotonic_time()"
        self.js(f"global.testTouch.notify_touch_down({at}, 0, {x}, {y}); 1")
        time.sleep(hold / 1000)
        self.js(f"global.testTouch.notify_touch_up({at}, 0); 1")

    def drag(self, x, y, to_x, to_y):
        at = "imports.gi.GLib.get_monotonic_time()"
        self.move(x, y)
        self.js(f"global.testPointer.notify_button({at}, {LEFT}, 1); 1")
        time.sleep(.1)
        for step in range(1, 21):
            self.move(x + (to_x - x) * step / 20, y + (to_y - y) * step / 20)
        time.sleep(.3)
        self.js(f"global.testPointer.notify_button({at}, {LEFT}, 0); 1")

    def key(self, code, *held):
        """A key by its place on the keyboard (evdev), as a real one sends it, while others are held."""
        for down, codes in ((1, (*held, code)), (0, (code, *held))):
            for each in codes:
                self.js(f"global.testKeys.notify_key(imports.gi.GLib.get_monotonic_time(), {each}, {down}); 1")
                time.sleep(.05)

    def keyboard_layout(self, name):
        self.js("const {Gio, GLib} = imports.gi; new Gio.Settings({schema_id: "
                "'org.gnome.desktop.input-sources'}).set_value('sources', new GLib.Variant('a(ss)', "
                f"[['xkb', '{name}']])); 1")
        time.sleep(1.2)

    def picture(self, path):
        shot = dbus.Interface(self.bus.get_object("org.gnome.Shell.Screenshot",
                                                  "/org/gnome/Shell/Screenshot"),
                              "org.gnome.Shell.Screenshot")
        shot.Screenshot(False, False, path)

    def brightness(self, x, y, w, h):
        """0 is black, 255 white."""
        path = f"{RUN}/shot.png"
        self.picture(path)
        value = subprocess.run(["convert", path, "-crop", f"{w}x{h}+{x}+{y}", "+repage", "-alpha", "off",
                                "-colorspace", "Gray", "-format", "%[fx:255*mean]", "info:"],
                               capture_output=True, text=True, check=True).stdout
        return float(value)


def answers(path):
    with socket.socket(socket.AF_UNIX) as s:
        return s.connect_ex(path) == 0


def wait(true, seconds, what):
    end = time.time() + 3 * seconds  # a computer that also does other things
    while time.time() < end:
        if true():
            return
        time.sleep(.05)
    raise AssertionError(f"waited {3 * seconds} s for {what}")
