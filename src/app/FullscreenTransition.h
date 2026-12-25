// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <functional>
#include <thread>

#include <QObject>
#include <QPoint>
#include <QRect>
#include <QSize>

class QWidget;

namespace chobi {

// Grows a window into fullscreen and shrinks it back, the way Windows animates maximizing but not
// fullscreen. What moves is the live picture of the window that the Windows compositor draws, so
// video keeps playing and nothing is laid out per frame. The compositor only scales such a picture
// down, so the window has its fullscreen size for the whole animation: it switches before growing
// and after shrinking, hidden from the screen.
// Elsewhere the desktop animates fullscreen itself (or chooses not to): there it just switches.
class FullscreenTransition final : public QObject {
  Q_OBJECT

 public:
  using Change = std::function<void()>;  // switches the window's state

  explicit FullscreenTransition(QWidget* window);
  ~FullscreenTransition() override;

  void enter(const Change& change);  // `change` has run when this returns
  void leave(const Change& change);  // `change` runs when the picture has shrunk
  bool isLeaving() const { return leave_ != nullptr; }
  void finishNow();

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  bool canAnimate() const;
  bool showPicture(const QRect& rect);
  void place(const QRect& rect, bool visible = true);  // in physical screen pixels
  void switchBehindStill(const QRect& rect, const Change& change);
  void animateTo(const QRect& target);
  void stopAnimation();
  void onAnimated();
  void cleanUp();
  void keepComposited();

  QWidget* window_;
  Change leave_;
  QRect home_;  // the window's contents before fullscreen, where it shrinks back to
  // The UI thread is busy for several frames while the window repaints at a new size, so the
  // picture is moved from a thread of its own. That thread owns current_ while it runs.
  std::thread animation_;
  std::atomic<bool> stop_{false};
  quint64 run_ = 0;
  QRect current_;
  void* source_ = nullptr;     // HWND of the window
  QPoint origin_;              // of the overlay on the screen
  void* overlay_ = nullptr;    // HWND the picture is drawn on; null: no animation
  void* thumbnail_ = nullptr;  // HTHUMBNAIL, the picture
  QSize size_;                 // of the picture before scaling
  void* backdrop_ = nullptr;   // HWND, black and out of sight
  void* black_ = nullptr;      // HTHUMBNAIL of it, behind the picture
  // Graphics drivers hand the whole display to an OpenGL window that covers the screen with
  // nothing above it ("exclusive fullscreen"). Every switch to and from that blanks the screen
  // for a moment: after entering, before leaving and when a menu opens. So this HWND, a single
  // all but clear pixel, stays above the fullscreen window.
  void* guard_ = nullptr;
};

}  // namespace chobi
