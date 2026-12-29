// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class QWindow;

namespace chobi {

// On GNOME with Wayland, Qt draws the title bar itself, in white unless the user chose dark for the
// whole desktop, and there is no way to ask it for another colour. This makes it dark all the same,
// also when the window gets a new one, as after fullscreen. Calling it again does no harm.
void darkenQtTitleBar(QWindow* window);

}  // namespace chobi
