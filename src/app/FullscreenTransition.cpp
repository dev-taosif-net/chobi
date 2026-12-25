// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/FullscreenTransition.h"

#include <utility>

#include <QCoreApplication>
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

// Going to maximized, Qt hears of the final size through its event queue. Painting before that
// would show a small picture in the corner of a black window.
void waitForSize(const QWidget* window) {
  const HWND hwnd = reinterpret_cast<HWND>(window->winId());
  const auto isCurrent = [&] {
    const QSizeF diff = QSizeF(window->size()) * window->devicePixelRatioF() -
                        QSizeF(clientRect(hwnd).size());
    return qAbs(diff.width()) < 2 && qAbs(diff.height()) < 2;
  };
  QElapsedTimer waiting;
  waiting.start();
  while (!isCurrent() && waiting.elapsed() < 100) {
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 10);
  }
}

// A cloaked window is drawn by the compositor, but isn't on the screen. It keeps the focus.
bool setCloaked(HWND hwnd, BOOL cloaked) {
  constexpr DWORD kCloak = 13;  // DWMWA_CLOAK
  return SUCCEEDED(DwmSetWindowAttribute(hwnd, kCloak, &cloaked, sizeof cloaked));
}

// Never focused, and clicks go through it. Above everything, or only above `owner`.
HWND createOverlay(DWORD extraStyle, const QRect& rect, HWND owner = nullptr) {
  static const ATOM windowClass = [] {
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ChobiFullscreenTransition";
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    return RegisterClassW(&wc);
  }();
  return CreateWindowExW(extraStyle | (owner ? 0 : WS_EX_TOPMOST) | WS_EX_TOOLWINDOW |
                             WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT,
                         MAKEINTATOM(windowClass), L"", WS_POPUP, rect.x(), rect.y(),
                         rect.width(), rect.height(), owner, nullptr,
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

FullscreenTransition::~FullscreenTransition() {
  cleanUp();
#ifdef Q_OS_WIN
  // Usually gone already, with the window that owns it.
  if (guard_ && IsWindow(static_cast<HWND>(guard_))) DestroyWindow(static_cast<HWND>(guard_));
#endif
}

void FullscreenTransition::enter(const Change& change) {
#ifdef Q_OS_WIN
  stopAnimation();
  if (std::exchange(leave_, nullptr)) {  // turn around: the window hasn't left fullscreen yet
    animateTo(clientRect(static_cast<HWND>(source_)));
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
  if (event->type() == QEvent::WindowStateChange || event->type() == QEvent::Move ||
      event->type() == QEvent::Resize) {
    keepComposited();
  }
  return QObject::eventFilter(watched, event);
}

void FullscreenTransition::keepComposited() {
#ifdef Q_OS_WIN
  if (QGuiApplication::platformName() != QLatin1String("windows")) return;
  const HWND guard = static_cast<HWND>(guard_);
  if (!window_->isFullScreen() || window_->isMinimized()) {
    if (guard) ShowWindow(guard, SW_HIDE);
    return;
  }
  const HWND hwnd = reinterpret_cast<HWND>(window_->winId());
  const QPoint corner = clientRect(hwnd).topLeft();
  if (!guard) {
    guard_ = createOverlay(0, {corner, QSize(1, 1)}, hwnd);
    if (!guard_) return;
    SetLayeredWindowAttributes(static_cast<HWND>(guard_), 0, 1, LWA_ALPHA);  // all but clear
  }
  SetWindowPos(static_cast<HWND>(guard_), HWND_TOP, corner.x(), corner.y(), 1, 1,
               SWP_NOACTIVATE | SWP_SHOWWINDOW);
#endif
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
  const QRect full = clientRect(hwnd);
  size_ = full.size();
  // No larger than needed: a player that is fullscreen on another monitor stays undisturbed.
  const QRect area = full.united(home_);
  origin_ = area.topLeft();
  overlay_ = createOverlay(WS_EX_NOREDIRECTIONBITMAP, area);
  backdrop_ = createOverlay(0, full);
  HTHUMBNAIL black = nullptr;
  HTHUMBNAIL thumbnail = nullptr;
  if (overlay_ && backdrop_ && setCloaked(static_cast<HWND>(backdrop_), TRUE) &&
      SUCCEEDED(DwmRegisterThumbnail(static_cast<HWND>(overlay_), static_cast<HWND>(backdrop_),
                                     &black)) &&
      SUCCEEDED(DwmRegisterThumbnail(static_cast<HWND>(overlay_), hwnd, &thumbnail))) {
    SetLayeredWindowAttributes(static_cast<HWND>(backdrop_), 0, 255, LWA_ALPHA);
    ShowWindow(static_cast<HWND>(backdrop_), SW_SHOWNOACTIVATE);
    UpdateWindow(static_cast<HWND>(backdrop_));
    black_ = black;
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
  const auto show = [&](void* picture, const QRect& at) {
    const QRect r = at.translated(-origin_);
    DWM_THUMBNAIL_PROPERTIES p{};
    p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_SOURCECLIENTAREAONLY;
    p.rcDestination = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
    p.fVisible = visible;
    p.fSourceClientAreaOnly = TRUE;
    DwmUpdateThumbnailProperties(static_cast<HTHUMBNAIL>(picture), &p);
  };
  // Not stretched to a window of another shape: like the video in it, with black at the sides.
  QRect picture(QPoint(), size_.scaled(rect.size(), Qt::KeepAspectRatio));
  picture.moveTopLeft(rect.topLeft() + QPoint((rect.width() - picture.width()) / 2,
                                              (rect.height() - picture.height()) / 2));
  show(black_, rect);
  show(thumbnail_, picture);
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
  if (entering) {
    setCloaked(hwnd, TRUE);
  } else {
    place(rect, false);
  }
  change();
  waitForSize(window_);
  // The first frame may still be on its way when repaint() returns; the second waits for it.
  for (int i = 0; i < 2; ++i) {
    window_->repaint();
    DwmFlush();
  }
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
  if (!overlay_ && !backdrop_) return;
  setCloaked(static_cast<HWND>(source_), FALSE);
  DwmFlush();  // the window is back before the picture goes
  for (void** picture : {&black_, &thumbnail_}) {
    if (*picture) DwmUnregisterThumbnail(static_cast<HTHUMBNAIL>(*picture));
    *picture = nullptr;
  }
  for (void** window : {&overlay_, &backdrop_}) {
    if (*window) DestroyWindow(static_cast<HWND>(*window));
    *window = nullptr;
  }
#endif
}

}  // namespace chobi
