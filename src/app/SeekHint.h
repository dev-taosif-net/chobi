// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QCache>
#include <QImage>
#include <QString>

#include "app/GlassPanel.h"

namespace chobi {

class ControlsBar;
class SeekSlider;

// The time under the mouse, the name of the chapter there and a small picture of it, just above the
// control bar while the mouse is over its seek bar. Lives beside the bar, not in it, and looks
// after itself, except for the pictures: those it asks for.
class SeekHint final : public GlassPanel {
  Q_OBJECT

 public:
  explicit SeekHint(ControlsBar* bar);

  // Whether there are pictures to be had of what is open now. Off forgets those there are so far.
  void setPicturesOn(bool on);
  void setPictureAspect(double aspect);  // of the video as shown; 0: unknown
  // The answer to pictureWanted(). Null: there are none, so no room is kept for them any more.
  void addPicture(double seconds, const QImage& picture);

  QString text() const { return text_; }  // the time
  QString chapter() const { return chapter_; }  // as shown, so maybe shortened; "" without one
  bool hasPictureArea() const { return !area_.isEmpty(); }
  const QImage& picture() const { return picture_; }  // null while it is still being made

 signals:
  void pictureWanted(double seconds, const QSize& box);  // in pixels of the screen

 protected:
  void paintEvent(QPaintEvent* event) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void showTime(double seconds, int x);
  QSize pictureSize() const;
  void wantPicture(double seconds);
  void endHover();
  void place();

  ControlsBar* bar_;
  SeekSlider* slider_;
  QString text_;
  QString chapter_;
  int x_ = 0;  // of the mouse, on the slider
  double seconds_ = 0;
  bool picturesOn_ = false;
  bool picturesFailed_ = false;  // until the next video
  double aspect_ = 0;
  QSize area_;  // for the picture; empty: none shown
  QImage picture_;
  QCache<int, QImage> pictures_;  // by milliseconds; the cost is in kilobytes
};

}  // namespace chobi
