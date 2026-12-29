// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class QWidget;

namespace chobi {

// Whether a window may put itself above the others. Wayland has no way to ask for that.
bool canStayOnTop();

// Whether it could after a start through XWayland, which AppSettings::aboveOnWayland asks for:
// on Wayland, if there is an XWayland. Stays true once Chobi runs that way.
bool xwaylandCouldKeepOnTop();

// Makes Qt start through XWayland, unless the user chose something else. Before QApplication.
void startThroughXWayland();

// Above the windows of other programs, or among them again. The window needs to exist already. It
// stays the same native window: QWidget::setWindowFlags() would make a new one, and with it a new
// OpenGL context, which means a black flash and a new start for mpv's renderer.
void setStaysOnTop(QWidget* window, bool onTop);

}  // namespace chobi
