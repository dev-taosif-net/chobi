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
constexpr qreal kMaxStepMs = 34;  // after a hiccup the picture moves on, it doesn't jump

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

FullscreenTransition::FullscreenTransition(QWidget* window, Layout layout)
    : QObject(window), window_(window), layout_(std::move(layout)) {
  timer_.setInterval(0);  // each step waits for the screen
  connect(&timer_, &QTimer::timeout, this, &FullscreenTransition::step);
  window->installEventFilter(this);
}

FullscreenTransition::~FullscreenTransition() {
  layout_ = [](const QSize&) {};  // the window is half gone
  cleanUp();
#ifdef Q_OS_WIN
  // Usually gone already, with the window that owns it.
  if (guard_ && IsWindow(static_cast<HWND>(guard_))) DestroyWindow(static_cast<HWND>(guard_));
#endif
}

void FullscreenTransition::enter(const Change& change) {
#ifdef Q_OS_WIN
  if (std::exchange(leave_, nullptr)) {  // turn around: the window hasn't left fullscreen yet
    animateTo(clientRect(static_cast<HWND>(source_)));
    return;
  }
  cleanUp();
  home_ = {};
  if (canAnimate()) {
    source_ = reinterpret_cast<HWND>(window_->winId());
    home_ = clientRect(static_cast<HWND>(source_));
    layOut(window_->size());  // unchanged for now, however large the window gets
    switchBehindStill(home_, change);
    return;
  }
#endif
  change();
}

void FullscreenTransition::leave(const Change& change) {
#ifdef Q_OS_WIN
  if (leave_) return;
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
  const Change change = std::exchange(leave_, nullptr);
  if (change) change();
  cleanUp();
}

bool FullscreenTransition::eventFilter(QObject* watched, QEvent* event) {
  // Every drawing waits for the screen, so Qt's own in between would halve the frame rate.
  if (event->type() == QEvent::UpdateRequest && timer_.isActive() && !painting_) return true;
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
  // No larger than needed: a player that is fullscreen on another monitor stays undisturbed.
  const QRect area = full.united(home_);
  origin_ = area.topLeft();
  overlay_ = createOverlay(WS_EX_NOREDIRECTIONBITMAP, area);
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
  const QRect r = rect.translated(-origin_);
  DWM_THUMBNAIL_PROPERTIES p{};
  p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE | DWM_TNP_VISIBLE;
  p.rcDestination = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
  p.rcSource = {0, 0, r.width(), r.height()};  // the part that is laid out; nothing is scaled
  p.fVisible = visible;
  DwmUpdateThumbnailProperties(static_cast<HTHUMBNAIL>(thumbnail_), &p);
#else
  Q_UNUSED(rect);
  Q_UNUSED(visible);
#endif
}

// Draws what has changed. repaint() would put it off if the window was drawn less than a frame ago.
void FullscreenTransition::paintNow() {
  painting_ = true;
  QEvent request(QEvent::UpdateRequest);
  QCoreApplication::sendEvent(window_, &request);
  painting_ = false;
}

void FullscreenTransition::layOut(const QSize& size) {
  if (size == laidOut_) return;
  laidOut_ = size;
  layout_(size);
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
    layOut({});
  }
  change();
  waitForSize(window_);
  // The first frame may still be on its way when paintNow() returns; the second waits for it.
  for (int i = 0; i < 2; ++i) {
    window_->update();
    paintNow();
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
  start_ = current_;
  target_ = target;
  elapsed_ = 0;
  clock_.start();
  timer_.start();
}

void FullscreenTransition::step() {
#ifdef Q_OS_WIN
  elapsed_ += qMin(clock_.nsecsElapsed() / 1e6, kMaxStepMs);
  clock_.restart();
  const bool last = elapsed_ >= kDurationMs;
  const qreal t =
      last ? 1 : QEasingCurve(QEasingCurve::OutCubic).valueForProgress(elapsed_ / kDurationMs);
  const auto between = [t](int a, int b) { return qRound(a + (b - a) * t); };
  const QRect rect(between(start_.x(), target_.x()), between(start_.y(), target_.y()),
                   between(start_.width(), target_.width()),
                   between(start_.height(), target_.height()));
  const qreal dpr = window_->devicePixelRatioF();
  layOut({qRound(rect.width() / dpr), qRound(rect.height() / dpr)});
  paintNow();
  // Right after drawing, which waits for the screen: the contents and the part of them on show
  // then change in the same refresh.
  place(rect);
  if (last) DwmFlush();
  if (last) onAnimated();
#endif
}

void FullscreenTransition::onAnimated() {
  timer_.stop();
  const Change change = std::exchange(leave_, nullptr);
  if (change) {
    switchBehindStill(home_, change);
  } else {
    cleanUp();
  }
}

// Back to the plain window, as it is now.
void FullscreenTransition::cleanUp() {
  timer_.stop();
  leave_ = nullptr;
  layOut({});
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
