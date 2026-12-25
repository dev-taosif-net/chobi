// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <vector>

#include <QPointF>
#include <QSlider>

#include "core/Chapter.h"

namespace chobi {

// Progress bar in milliseconds. Click anywhere for an exact jump, drag for keyframe-fast
// scrubbing, as mpv's OSC does. Repaints only when the handle moves by at least one pixel.
// Marks where chapters start and the section being repeated.
class SeekSlider final : public QSlider {
  Q_OBJECT

 public:
  explicit SeekSlider(QWidget* parent = nullptr);

  void setDuration(double seconds);
  void setPosition(double seconds);
  void setChapters(const std::vector<core::Chapter>& chapters);
  const std::vector<core::Chapter>& chapters() const { return chapters_; }
  void setLoop(double start, double end);  // negative: not set

  int xFor(double seconds) const;        // the pixel where a click seeks to this time
  std::vector<int> chapterMarks() const;  // the pixels of the marks shown, left to right

 signals:
  void seekRequested(double seconds, bool exact);
  // The mouse is over the bar at `x`, where a click would seek to `seconds` (while dragging: the
  // time dragged to). Also when that time changes under a still mouse.
  void hovered(double seconds, int x);
  void hoverEnded();

 protected:
  bool event(QEvent* event) override;
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;

 private:
  // The pixel for the start of the video, and how many there are from there to its end.
  struct Scale {
    int left, span;
  };
  Scale scale() const;
  QRect handleRect() const;
  int pixelFor(int value) const;
  int valueAt(int x) const;
  std::optional<int> clickTarget(const QPointF& pos) const;
  void updateHover();
  void endHover();

  int pressValue_ = 0;     // where the last press put the handle
  bool dragging_ = false;  // moved past the drag threshold since that press
  double position_ = 0;    // exact; the handle only follows by the pixel
  std::vector<core::Chapter> chapters_;
  double loopStart_ = -1;
  double loopEnd_ = -1;
  std::optional<QPointF> hover_;  // the mouse, while it is over the bar or dragging
};

}  // namespace chobi
