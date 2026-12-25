// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>

#include <QElapsedTimer>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QTimer>

class QWidget;

namespace chobi {

// Grows a window into fullscreen and shrinks it back, the way Windows animates maximizing but not
// fullscreen. The real window has its fullscreen size for the whole animation, hidden from the
// screen: it switches before growing and after shrinking. Its contents are laid out anew for each
// step, as when dragging the window's edge, and the Windows compositor shows just that part of it.
// So text and buttons keep their size, and video keeps playing.
// Elsewhere the desktop animates fullscreen itself (or chooses not to): there it just switches.
class FullscreenTransition final : public QObject {
  Q_OBJECT

 public:
  using Change = std::function<void()>;  // switches the window's state

  // Lays out the window's contents in its top left corner, at a size; invalid: the window's own.
  using Layout = std::function<void(const QSize&)>;

  FullscreenTransition(QWidget* window, Layout layout);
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
  void layOut(const QSize& size);
  void paintNow();
  void switchBehindStill(const QRect& rect, const Change& change);
  void animateTo(const QRect& target);
  void step();
  void onAnimated();
  void cleanUp();
  void keepComposited();

  QWidget* window_;
  Change leave_;
  QRect home_;  // the window's contents before fullscreen, where it shrinks back to
  QTimer timer_;
  QElapsedTimer clock_;
  qreal elapsed_ = 0;
  QRect start_, target_, current_;
  Layout layout_;
  QSize laidOut_;
  bool painting_ = false;
  void* source_ = nullptr;     // HWND of the window
  QPoint origin_;              // of the overlay on the screen
  void* overlay_ = nullptr;    // HWND the picture is drawn on; null: no animation
  void* thumbnail_ = nullptr;  // HTHUMBNAIL, the picture
  // Graphics drivers hand the whole display to an OpenGL window that covers the screen with
  // nothing above it ("exclusive fullscreen"). Every switch to and from that blanks the screen
  // for a moment: after entering, before leaving and when a menu opens. So this HWND, a single
  // all but clear pixel, stays above the fullscreen window.
  void* guard_ = nullptr;
};

}  // namespace chobi
