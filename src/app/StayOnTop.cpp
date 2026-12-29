// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/StayOnTop.h"

#include <QGuiApplication>
#include <QWidget>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace chobi {

bool canStayOnTop() {
  return !QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
}

bool xwaylandCouldKeepOnTop() {
#ifdef Q_OS_LINUX
  return !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && !qEnvironmentVariableIsEmpty("DISPLAY");
#else
  return false;
#endif
}

void startThroughXWayland() {
  if (!xwaylandCouldKeepOnTop() || !qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) return;
  qputenv("QT_QPA_PLATFORM", "xcb;wayland");  // the second if the first doesn't work after all
}

void setStaysOnTop(QWidget* window, bool onTop) {
#ifdef Q_OS_WIN
  // Without Qt, which would work out the window's whole style anew, also while it is maximized.
  if (QGuiApplication::platformName() == QLatin1String("windows")) {
    SetWindowPos(reinterpret_cast<HWND>(window->winId()), onTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0,
                 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return;
  }
#endif
  // On X11 this only tells the window manager.
  if (QWindow* handle = window->windowHandle()) {
    handle->setFlag(Qt::WindowStaysOnTopHint, onTop);
  }
}

}  // namespace chobi
