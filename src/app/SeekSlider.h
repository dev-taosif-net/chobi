// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include <QPointF>
#include <QSlider>

namespace chobi {

// Progress bar in milliseconds. Click anywhere for an exact jump, drag for keyframe-fast
// scrubbing, as mpv's OSC does. Repaints only when the handle moves by at least one pixel.
class SeekSlider final : public QSlider {
  Q_OBJECT

 public:
  explicit SeekSlider(QWidget* parent = nullptr);

  void setDuration(double seconds);
  void setPosition(double seconds);

 signals:
  void seekRequested(double seconds, bool exact);
  // The mouse is over the bar at `x`, where a click would seek to `seconds` (while dragging: the
  // time dragged to). Also when that time changes under a still mouse.
  void hovered(double seconds, int x);
  void hoverEnded();

 protected:
  bool event(QEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;

 private:
  int pixelFor(int value) const;
  int valueAt(int x) const;
  std::optional<int> clickTarget(const QPointF& pos) const;
  void updateHover();
  void endHover();

  int pressValue_ = 0;     // where the last press put the handle
  bool dragging_ = false;  // moved past the drag threshold since that press
  double position_ = 0;    // exact; the handle only follows by the pixel
  std::optional<QPointF> hover_;  // the mouse, while it is over the bar or dragging
};

}  // namespace chobi
