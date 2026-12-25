// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/FullscreenTransition.h"

#include <utility>

#include <QEasingCurve>
#include <QElapsedTimer>
#include <QEvent>
#include <QGuiApplication>
#include <QWidget>

#ifdef Q_OS_WIN
#include <windows.h>

#include <dwmapi.h>
#endif

namespace chobi {

#ifdef Q_OS_WIN
namespace {

constexpr qreal kDurationMs = 220;
constexpr qreal kMaxStepMs = 25;  // after a hiccup the picture moves on, it doesn't jump

QRect clientRect(HWND hwnd) {
  RECT r{};
  POINT origin{};
  GetClientRect(hwnd, &r);
  ClientToScreen(hwnd, &origin);
  return {origin.x, origin.y, r.right, r.bottom};
}

QRect monitorRect(HWND hwnd) {
  MONITORINFO info{};
  info.cbSize = sizeof info;
  GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info);
  const RECT& r = info.rcMonitor;
  return {r.left, r.top, r.right - r.left, r.bottom - r.top};
}

// A cloaked window is drawn by the compositor, but isn't on the screen. It keeps the focus.
bool setCloaked(HWND hwnd, BOOL cloaked) {
  constexpr DWORD kCloak = 13;  // DWMWA_CLOAK
  return SUCCEEDED(DwmSetWindowAttribute(hwnd, kCloak, &cloaked, sizeof cloaked));
}

// Above everything, never focused, and clicks go through it.
HWND createOverlay(DWORD extraStyle, const QRect& rect) {
  static const ATOM windowClass = [] {
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ChobiFullscreenTransition";
    return RegisterClassW(&wc);
  }();
  return CreateWindowExW(extraStyle | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
                             WS_EX_LAYERED | WS_EX_TRANSPARENT,
                         MAKEINTATOM(windowClass), L"", WS_POPUP, rect.x(), rect.y(),
                         rect.width(), rect.height(), nullptr, nullptr,
                         GetModuleHandleW(nullptr), nullptr);
}

// Covers part of the screen with a copy of what it shows now.
HWND createStill(const QRect& rect) {
  const HWND still = createOverlay(0, rect);
  if (!still) return nullptr;
  const HDC screen = GetDC(nullptr);
  const HDC copy = CreateCompatibleDC(screen);
  const HBITMAP bitmap = CreateCompatibleBitmap(screen, rect.width(), rect.height());
  const HGDIOBJ previous = SelectObject(copy, bitmap);
  BitBlt(copy, 0, 0, rect.width(), rect.height(), screen, rect.x(), rect.y(), SRCCOPY);
  POINT to{rect.x(), rect.y()};
  POINT from{};
  SIZE size{rect.width(), rect.height()};
  UpdateLayeredWindow(still, screen, &to, &size, copy, &from, 0, nullptr, ULW_OPAQUE);
  SelectObject(copy, previous);
  DeleteObject(bitmap);
  DeleteDC(copy);
  ReleaseDC(nullptr, screen);
  ShowWindow(still, SW_SHOWNOACTIVATE);
  return still;
}

}  // namespace
#endif

FullscreenTransition::FullscreenTransition(QWidget* window) : QObject(window), window_(window) {
  window->installEventFilter(this);
}

FullscreenTransition::~FullscreenTransition() { cleanUp(); }

void FullscreenTransition::enter(const Change& change) {
#ifdef Q_OS_WIN
  stopAnimation();
  if (std::exchange(leave_, nullptr)) {  // turn around: the window hasn't left fullscreen yet
    animateTo(monitorRect(static_cast<HWND>(source_)));
    return;
  }
  cleanUp();
  home_ = {};
  if (canAnimate()) {
    source_ = reinterpret_cast<HWND>(window_->winId());
    home_ = clientRect(static_cast<HWND>(source_));
    switchBehindStill(home_, change);
    return;
  }
#endif
  change();
}

void FullscreenTransition::leave(const Change& change) {
#ifdef Q_OS_WIN
  if (leave_) return;
  stopAnimation();
  if (overlay_ || (home_.isValid() && canAnimate() &&
                   showPicture(clientRect(reinterpret_cast<HWND>(window_->winId()))))) {
    leave_ = change;
    animateTo(home_);
    return;
  }
#endif
  change();
}

void FullscreenTransition::finishNow() {
  stopAnimation();
  const Change change = std::exchange(leave_, nullptr);
  if (change) change();
  cleanUp();
}

bool FullscreenTransition::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::Hide || event->type() == QEvent::Close ||
      (event->type() == QEvent::WindowStateChange && window_->isMinimized())) {
    cleanUp();
  }
  return QObject::eventFilter(watched, event);
}

bool FullscreenTransition::canAnimate() const {
#ifdef Q_OS_WIN
  // Settings > Accessibility > Visual effects > Animation effects.
  BOOL enabled = TRUE;
  SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
  return enabled && QGuiApplication::platformName() == QLatin1String("windows") &&
         window_->isVisible() && !window_->isMinimized();
#else
  return false;
#endif
}

// Puts the picture on the screen in place of the window.
bool FullscreenTransition::showPicture(const QRect& rect) {
#ifdef Q_OS_WIN
  const HWND hwnd = reinterpret_cast<HWND>(window_->winId());
  source_ = hwnd;
  overlay_ = createOverlay(
      WS_EX_NOREDIRECTIONBITMAP,
      {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
       GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN)});
  HTHUMBNAIL thumbnail = nullptr;
  if (overlay_ &&
      SUCCEEDED(DwmRegisterThumbnail(static_cast<HWND>(overlay_), hwnd, &thumbnail))) {
    thumbnail_ = thumbnail;
    place(rect);
    ShowWindow(static_cast<HWND>(overlay_), SW_SHOWNOACTIVATE);
    DwmFlush();  // the picture is there before the window goes
    if (setCloaked(hwnd, TRUE)) return true;
  }
  cleanUp();
#else
  Q_UNUSED(rect);
#endif
  return false;
}

void FullscreenTransition::place(const QRect& rect, bool visible) {
#ifdef Q_OS_WIN
  current_ = rect;
  const QRect r = rect.translated(-GetSystemMetrics(SM_XVIRTUALSCREEN),
                                  -GetSystemMetrics(SM_YVIRTUALSCREEN));
  DWM_THUMBNAIL_PROPERTIES p{};
  p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_SOURCECLIENTAREAONLY;
  p.rcDestination = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
  p.fVisible = visible;
  p.fSourceClientAreaOnly = TRUE;
  DwmUpdateThumbnailProperties(static_cast<HTHUMBNAIL>(thumbnail_), &p);
#else
  Q_UNUSED(rect);
  Q_UNUSED(visible);
#endif
}

// A window that changes size shows stale and blank parts until it has painted. A still of `rect`,
// where the window (or its picture) is now, covers that up.
void FullscreenTransition::switchBehindStill(const QRect& rect, const Change& change) {
#ifdef Q_OS_WIN
  const HWND hwnd = static_cast<HWND>(source_);
  const bool entering = !overlay_;
  const HWND still = createStill(rect);
  DwmFlush();
  if (entering) {
    setCloaked(hwnd, TRUE);
  } else {
    place(rect, false);
  }
  change();
  window_->repaint();
  DwmFlush();  // the new frame reaches the compositor
  DwmFlush();
  if (!entering) {
    cleanUp();
  } else if (showPicture(rect)) {
    animateTo(clientRect(hwnd));
  } else {
    setCloaked(hwnd, FALSE);
  }
  if (still) DestroyWindow(still);
#else
  Q_UNUSED(rect);
  change();
#endif
}

void FullscreenTransition::animateTo(const QRect& target) {
#ifdef Q_OS_WIN
  stop_ = false;
  animation_ = std::thread([this, target, start = current_, run = ++run_] {
    const QEasingCurve easing(QEasingCurve::OutCubic);
    const auto between = [](int a, int b, qreal t) { return qRound(a + (b - a) * t); };
    QElapsedTimer clock;
    clock.start();
    qreal elapsed = 0;
    while (!stop_ && elapsed < kDurationMs) {
      const qreal t = easing.valueForProgress(elapsed / kDurationMs);
      place({between(start.x(), target.x(), t), between(start.y(), target.y(), t),
             between(start.width(), target.width(), t),
             between(start.height(), target.height(), t)});
      if (FAILED(DwmFlush())) break;  // waits for the screen's next refresh
      elapsed += qMin(clock.nsecsElapsed() / 1e6, kMaxStepMs);
      clock.restart();
    }
    if (stop_) return;
    place(target);
    DwmFlush();
    // Queued: by the time it arrives, a newer animation may have started.
    QMetaObject::invokeMethod(this, [this, run] { if (run == run_) onAnimated(); },
                              Qt::QueuedConnection);
  });
#else
  Q_UNUSED(target);
#endif
}

void FullscreenTransition::stopAnimation() {
  ++run_;
  stop_ = true;
  if (animation_.joinable()) animation_.join();
}

void FullscreenTransition::onAnimated() {
  stopAnimation();
  const Change change = std::exchange(leave_, nullptr);
  if (change) {
    switchBehindStill(home_, change);
  } else {
    cleanUp();
  }
}

// Back to the plain window, as it is now.
void FullscreenTransition::cleanUp() {
  stopAnimation();
  leave_ = nullptr;
#ifdef Q_OS_WIN
  if (!overlay_) return;
  setCloaked(static_cast<HWND>(source_), FALSE);
  DwmFlush();  // the window is back before the picture goes
  if (thumbnail_) DwmUnregisterThumbnail(static_cast<HTHUMBNAIL>(thumbnail_));
  DestroyWindow(static_cast<HWND>(overlay_));
  overlay_ = nullptr;
  thumbnail_ = nullptr;
#endif
}

}  // namespace chobi
