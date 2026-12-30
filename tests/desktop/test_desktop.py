#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Chobi on a real GNOME desktop with Wayland: what no offscreen test can see.

Usage: test_desktop.py CHOBI [NAME...]     CHOBI: the program, or an AppImage's AppRun
See docs/testing.md for what it needs. Pictures of failures go to $CHOBI_DESKTOP_SHOTS.
"""
import contextlib
import glob
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time

import shell
from shell import ENV, LEFT, RIGHT, RUN, wait

CHOBI = os.path.abspath(sys.argv[1])
HERE = os.path.dirname(os.path.abspath(__file__))
ENTRY = "io.github.dev_taosif_net.Chobi.desktop"
SHIPPED = os.path.join(HERE, "../../packaging/linux", ENTRY)
VIDEO = f"{RUN}/video.mkv"
F, I, O, T = 33, 23, 24, 20  # places on the keyboard
C, N, R, U = 46, 49, 19, 22
ESC, LSHIFT, SLASH, F1, ARROW_RIGHT = 1, 42, 53, 59, 106
started = []


def chobi(*arguments, window=(200, 120, 700, 460), program=CHOBI, **environment):
    process = subprocess.Popen([program, *arguments], env={**ENV, **environment}, cwd=RUN,
                               stdout=open(f"{RUN}/chobi.log", "ab"), stderr=subprocess.STDOUT)
    started.append(process)
    wait(lambda: desk.window(process.pid), 20, "Chobi's window")
    time.sleep(1)
    if window:
        desk.place(process.pid, *window)
    desk.focus(process.pid)
    return process.pid


def settings(text):
    os.makedirs(f"{ENV['HOME']}/.config/Chobi", exist_ok=True)
    with open(f"{ENV['HOME']}/.config/Chobi/settings.ini", "w", encoding="utf8") as f:
        f.write(text)


def open_menu(pid):
    w = desk.window(pid)
    for _ in range(3):  # the window may still be on its way to the front
        desk.click(w["x"] + 250, w["y"] + 90, RIGHT)
        try:
            wait(lambda: desk.menus(pid), 2, "the menu")
            time.sleep(.35)
            return w
        except AssertionError:
            desk.calm()
    raise AssertionError("the menu did not open")


def closes(pid, x, y, hold, where):
    desk.click(x, y, LEFT, hold)
    try:
        wait(lambda: not desk.menus(pid), 1.5, "")
    except AssertionError:
        raise AssertionError(f"the menu stayed open after a click of {hold} ms on {where}") from None
    desk.calm()


def open_from_desktop(entry):
    """The video, as the Files app opens it."""
    desk.js("""const {Gio} = imports.gi; const Info = imports.gi.GioUnix?.DesktopAppInfo ?? Gio.DesktopAppInfo;
        Info.new_from_filename('%s').launch([Gio.File.new_for_path('%s')],
            global.create_app_launch_context(global.display.get_current_time_roundtrip(), -1)); 1"""
            % (entry, VIDEO))


def busy(pid, seconds):
    """Chobi doesn't answer for a while, like on a slow computer."""
    os.kill(pid, signal.SIGSTOP)
    threading.Timer(seconds, os.kill, (pid, signal.SIGCONT)).start()


@contextlib.contextmanager
def another_desktop(*arguments):
    """A bus of its own, where only portal.py answers as the desktop."""
    bus = f"unix:path={RUN}/other"
    helpers = [subprocess.Popen(["dbus-daemon", "--session", "--nofork", f"--address={bus}"])]
    try:
        wait(lambda: os.path.exists(f"{RUN}/other"), 5, "a bus")
        helpers.append(subprocess.Popen(["python3", f"{HERE}/portal.py", VIDEO, f"{RUN}/asked", *arguments],
                                        env={**ENV, "DBUS_SESSION_BUS_ADDRESS": bus}))
        time.sleep(1)
        yield bus
    finally:
        for helper in helpers:
            helper.kill()
            helper.wait()
        if os.path.exists(f"{RUN}/other"):
            os.remove(f"{RUN}/other")


def title_bar_is_dark(pid):
    def light():
        w = desk.window(pid)
        return desk.brightness(w["x"] + 40, w["y"] + 6, 120, 22)

    wait(lambda: light() < 90, 5, "a dark title bar")
    for _ in range(2):  # leaving fullscreen makes a new one
        desk.key(F)
        time.sleep(1.5)
    assert not desk.window(pid)["fullscreen"]
    wait(lambda: light() < 90, 5, "a dark title bar after fullscreen")


# --- the tests


def test_menu_closes_on_a_click_anywhere():
    pid = chobi()
    for hold in (0, 80):
        for where in ("the title bar", "the window", "the desktop", "the panel"):
            w = open_menu(pid)
            x, y = {"the title bar": (w["x"] + 200, w["y"] + 15), "the window": (w["x"] + 30, w["y"] + 300),
                    "the desktop": (1200, 700), "the panel": (330, 10)}[where]
            closes(pid, x, y, hold, where)


def test_menu_closes_on_the_title_bar_of_a_busy_chobi():
    pid = chobi()
    for _ in range(3):
        w = open_menu(pid)
        busy(pid, .25)
        closes(pid, w["x"] + 200, w["y"] + 15, 80, "the title bar")


def test_menu_closes_on_the_panel_above_a_maximized_window():
    pid = chobi()
    desk.maximize(pid)
    for hold in (0, 0, 15, 80):
        open_menu(pid)
        closes(pid, 330, 10, hold, "the panel")


def test_menu_closes_on_a_tap_on_the_title_bar():
    pid = chobi()
    w = open_menu(pid)
    desk.tap(w["x"] + 200, w["y"] + 15)
    wait(lambda: not desk.menus(pid), 1.5, "the menu to close after a tap")


def test_submenu_opens_stays_and_closes():
    pid = chobi(VIDEO)
    w = open_menu(pid)
    menu = desk.menus(pid)[0]
    x, y = menu["x"] + 100, menu["y"] + 111  # Audio, below the two large buttons
    for step in range(5):
        desk.move(x - 20 + 5 * step, y)
    wait(lambda: len(desk.menus(pid)) == 2, 3, "the submenu")
    time.sleep(.5)
    assert len(desk.menus(pid)) == 2, "the submenu closed by itself"
    desk.click(x, y)  # on the entry the submenu belongs to
    time.sleep(.4)
    assert desk.menus(pid), "a click in the menu closed it"
    closes(pid, w["x"] + 200, w["y"] + 15, 0, "the title bar")


def test_shortcuts_on_a_bangla_keyboard():
    pid = chobi()
    try:
        for layout in ("us", "bd", "in+ben_probhat", "ru"):
            desk.keyboard_layout(layout)
            for fullscreen in (True, False):
                desk.key(F)
                wait(lambda: desk.window(pid)["fullscreen"] == fullscreen, 4,
                     f"F to work with the layout {layout}")
                time.sleep(.8)
    finally:
        desk.keyboard_layout("us")


def test_opening_a_video_brings_the_window_forward():
    folder = f"{ENV['HOME']}/.local/share/applications"
    os.makedirs(folder, exist_ok=True)
    with open(SHIPPED, encoding="utf8") as f:
        entry = re.sub(r"(?m)^Exec=chobi", f"Exec={CHOBI}", f.read())
    with open(f"{folder}/{ENTRY}", "w", encoding="utf8") as f:
        f.write(entry)
    first = chobi()
    other = chobi("--new-window", window=(150, 80, 900, 600))
    try:
        for minimized in (True, False):
            if minimized:
                desk.on(first, "w.minimize();")
            time.sleep(.5)
            desk.focus(other)
            desk.click(1200, 700)
            desk.focus(other)
            open_from_desktop(f"{folder}/{ENTRY}")
            wait(lambda: desk.window(first)["title"].startswith("video"), 8, "the video to open")
            wait(lambda: desk.window(first)["focus"] and not desk.window(first)["minimized"], 5,
                 "the minimized window to come back" if minimized else "the window to come forward")
    finally:
        os.remove(f"{folder}/{ENTRY}")


def test_files_are_chosen_in_the_desktops_own_dialog():
    # Debian's and Ubuntu's Qt would take GTK's dialog; the AppImage has to find the way by itself.
    theme = {} if os.path.basename(CHOBI) == "AppRun" else {"QT_QPA_PLATFORMTHEME": "xdgdesktopportal"}
    with another_desktop() as bus:
        pid = chobi(DBUS_SESSION_BUS_ADDRESS=bus, **theme)
        desk.key(O)
        wait(lambda: os.path.exists(f"{RUN}/asked"), 5, "Chobi to ask the desktop for a file")
        wait(lambda: desk.window(pid)["title"].startswith("video"), 5, "the chosen video")


def test_the_appimage_adds_itself_to_the_app_menu():
    program = CHOBI
    if os.path.basename(CHOBI) != "AppRun":  # laid out as in the AppImage
        packaging, share = os.path.join(HERE, "../../packaging/linux"), f"{RUN}/usr/share"
        icon = ENTRY.replace(".desktop", ".svg")
        for source, folder in ((CHOBI, f"{RUN}/usr/bin"), (f"{packaging}/{ENTRY}", f"{share}/applications"),
                               (f"{packaging}/{icon}", f"{share}/icons/hicolor/scalable/apps")):
            os.makedirs(folder, exist_ok=True)
            shutil.copy(source, folder)
        program = f"{RUN}/usr/bin/{os.path.basename(CHOBI)}"
    image = f"{RUN}/Videos & 100% fun/Chobi.AppImage"
    os.makedirs(os.path.dirname(image), exist_ok=True)
    with open(image, "w", encoding="utf8") as f:
        f.write(f"#!/bin/sh\nAPPIMAGE='{image}' exec '{program}' \"$@\"\n")
    os.chmod(image, 0o755)
    entry = f"{ENV['HOME']}/.local/share/applications/{ENTRY}"
    pid = chobi(window=(200, 120, 800, 500), program=image)
    try:
        time.sleep(3)  # it asks a little after the start
        desk.click(200 + 624, 120 + 85)  # Add
        wait(lambda: os.path.exists(entry), 5, "the entry in the app menu")
        # As GNOME sees it: it leaves out what it can't start.
        openers = "imports.gi.Gio.AppInfo.get_all_for_type('video/x-matroska').map(a => a.get_id())"
        wait(lambda: ENTRY in desk.js(openers), 5, "Chobi among the programs that open videos")
        open_from_desktop(entry)
        wait(lambda: desk.window(pid)["title"].startswith("video"), 15, "the video to open")
    finally:
        if os.path.exists(entry):
            os.remove(entry)


def test_the_title_bar_is_dark():
    title_bar_is_dark(chobi())


def test_the_title_bar_is_dark_on_a_slow_desktop():
    # Qt asks the desktop for its colours too. Its answer, light, must not be the last one.
    with another_desktop("0.3") as bus:
        title_bar_is_dark(chobi(DBUS_SESSION_BUS_ADDRESS=bus))


def three_videos():
    paths = [f"{RUN}/queue/{name}.mkv" for name in ("eins", "drei", "zwei")]
    os.makedirs(f"{RUN}/queue", exist_ok=True)
    for path in paths:
        shutil.copy(VIDEO, path)
    return paths


def the_dialog(pid):
    wait(lambda: desk.dialogs(pid), 4, "the dialog")
    time.sleep(.5)
    return desk.dialogs(pid)[0]


def test_several_videos_make_a_queue():
    pid = chobi(*three_videos())
    plays = lambda name: wait(lambda: desk.window(pid)["title"].startswith(name), 6, f"{name} to play")
    plays("drei")  # as a folder shows them: drei, eins, zwei
    desk.key(U)
    dialog = the_dialog(pid)
    assert dialog["focus"], "the queue doesn't get the keys"
    x, first, row = dialog["x"] + 200, dialog["y"] + 109, 42
    desk.drag(x, first + 2 * row, x, first + row - 12)  # the last one between the other two
    time.sleep(.5)
    for place, name in ((2, "eins"), (0, "drei")):  # none is lost on the way
        for _ in range(2):
            desk.click(x, first + place * row, hold=60)
        plays(name)
    desk.key(ESC)
    wait(lambda: not desk.dialogs(pid), 3, "the queue to close")
    desk.key(N)
    plays("zwei")
    desk.key(N)
    plays("eins")


def test_a_folder_plays_in_the_window_that_is_open():
    folder = os.path.dirname(three_videos()[0])
    pid = chobi(VIDEO)
    subprocess.run([CHOBI, folder], env=ENV, timeout=30, check=True)  # hands it over and ends
    wait(lambda: desk.window(pid)["title"].startswith("drei"), 8, "the folder's first video")
    desk.focus(pid)
    desk.key(N)
    wait(lambda: desk.window(pid)["title"].startswith("eins"), 6, "the second one")


def test_the_list_of_shortcuts():
    pid = chobi()
    try:
        for layout, keys in (("us", ((SLASH, LSHIFT), (F1,))), ("de", ((12, LSHIFT),)), ("bd", ((F1,),))):
            desk.keyboard_layout(layout)
            for key in keys:
                desk.key(*key)
                assert the_dialog(pid)["focus"]
                desk.key(ESC)
                wait(lambda: not desk.dialogs(pid), 3, f"the list to close with the layout {layout}")
                time.sleep(.3)
    finally:
        desk.keyboard_layout("us")


def test_a_turned_video_and_its_screenshot():
    data = f"{ENV['HOME']}/.local/share/Chobi"
    os.makedirs(data, exist_ok=True)
    with open(f"{data}/resume.tsv", "w", encoding="utf8") as f:
        f.write("chobi-resume 5\n0.0\t%d\t%d:video.mkv\t%s\t60.0\t\trotate=90 brightness=-40\n"
                % (time.time(), os.path.getsize(VIDEO), VIDEO))
    try:
        pid = chobi(VIDEO)
        w = desk.window(pid)
        middle = lambda: desk.brightness(w["x"] + w["w"] // 2 - 40, w["y"] + 200, 80, 80)
        wait(lambda: 60 < middle() < 200, 6, "the picture, darker than white")
        assert desk.brightness(w["x"] + 20, w["y"] + 200, 80, 80) < 20, "the video isn't upright"
        desk.key(C)
        shots = lambda: glob.glob(f"{ENV['HOME']}/**/video*.png", recursive=True)
        wait(shots, 5, "the screenshot")
        size = lambda: subprocess.run(["identify", "-format", "%wx%h", shots()[0]], capture_output=True, text=True).stdout
        wait(lambda: size() != "", 5, "the screenshot to be written")
        assert size() == "360x640", f"the screenshot is {size()}"
    finally:
        os.remove(f"{data}/resume.tsv")


def test_a_video_shows_without_a_graphics_card():
    pid = chobi(VIDEO)
    w = desk.window(pid)
    wait(lambda: desk.brightness(w["x"] + 250, w["y"] + 150, 200, 100) > 180, 5, "the white video to be white")


def test_always_on_top_through_xwayland():
    pid = chobi()
    assert not desk.window(pid)["x11"], "Chobi should use Wayland unless told otherwise"
    desk.key(T)
    time.sleep(.5)
    assert not desk.window(pid)["above"]
    settings("[window]\naboveOnWayland=true\n")
    pid = chobi("--new-window", VIDEO)
    assert desk.window(pid)["x11"], "the setting did not lead to XWayland"
    desk.key(T)
    wait(lambda: desk.window(pid)["above"], 3, "the window to stay above others")
    desk.key(T)
    wait(lambda: not desk.window(pid)["above"], 3, "the window to be like others again")
    desk.key(I)

    def in_the_corner():
        w = desk.window(pid)
        return w["above"] and w["w"] < 600 and w["x"] + w["w"] > 1200 and w["y"] + w["h"] > 720

    wait(in_the_corner, 5, "the mini player in the corner, above others")


# ---


def main():
    global desk
    desk = shell.Shell()
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "color=white:s=640x360:r=25", "-f",
                    "lavfi", "-i", "anullsrc", "-t", "60", "-c:v", "libx264", "-preset", "ultrafast", "-c:a", "aac",
                    VIDEO], check=True)
    failed = []
    names = [n for n in globals() if n.startswith("test_")]
    for name in names:
        if len(sys.argv) > 2 and not any(part in name for part in sys.argv[2:]):
            continue
        settings("[updates]\nautoCheck=false\n")
        began = time.time()
        try:
            globals()[name]()
            for process in started:  # nor may anything of this end the program
                assert process.poll() is None, f"Chobi ended by itself ({process.returncode})"
            print(f"PASS {name} ({time.time() - began:.0f} s)", flush=True)
        except Exception as error:  # the other tests still count
            failed.append(name)
            print(f"FAIL {name}: {type(error).__name__}: {error}", flush=True)
            folder = os.environ.get("CHOBI_DESKTOP_SHOTS")
            if folder:
                folder = os.path.abspath(folder)  # the shell, which saves it, runs elsewhere
                os.makedirs(folder, exist_ok=True)
                desk.picture(f"{folder}/{name}.png")
        finally:
            while started:
                process = started.pop()
                process.kill()
                process.wait()
            desk.calm()
    if failed:
        print(open(f"{RUN}/chobi.log", encoding="utf8", errors="replace").read()[-2000:])
    desk.stop()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
