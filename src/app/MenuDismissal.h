// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class QMenu;

namespace chobi {

// Closes the menu, and the ones it belongs to, on clicks that Qt says nothing about. On Wayland
// those are the ones on the window's own title bar, which Qt draws itself, and on GNOME's top bar
// while a maximized window is under it. Call it whenever the menu is shown; it lasts until the menu
// is hidden. Does nothing on other systems, where a click outside always arrives.
void closeOnUnseenClicks(QMenu* menu);

}  // namespace chobi
