// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/SeekSlider.h"

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QWheelEvent>

namespace chobi {

SeekSlider::SeekSlider(QWidget* parent) : QSlider(Qt::Horizontal, parent) {
  setFocusPolicy(Qt::NoFocus);
  setRange(0, 0);
  setTracking(false);
  setMouseTracking(true);
  connect(this, &QSlider::sliderMoved, this, [this](int v) {
    // A click already seeked on press; hand jitter during it is not a drag.
    const int moved = std::abs(pixelFor(v) - pixelFor(pressValue_));
    if (!dragging_ && moved < QApplication::startDragDistance()) return;
    dragging_ = true;
    emit seekRequested(v / 1000.0, false);
  });
  // Like mpv's OSC, a drag ends where its last keyframe seek landed: no seek on release. An exact
  // seek there froze the picture again while mpv decoded up to the drop point; after a plain
  // click it restarted the exact seek the press had just started.
  connect(this, &QSlider::sliderReleased, this, [this] { dragging_ = false; });
}

void SeekSlider::setDuration(double seconds) {
  const double ms = std::isfinite(seconds) && seconds > 0 ? seconds * 1000.0 : 0.0;
  {
    const QSignalBlocker block(this);
    setRange(0, static_cast<int>(std::min(ms, 2.0e9)));
  }
  setEnabled(maximum() > 0);
  updateHover();
}

void SeekSlider::setPosition(double seconds) {
  position_ = seconds;
  if (isSliderDown() || maximum() <= 0) return;
  const int v = qBound(0, static_cast<int>(seconds * 1000.0), maximum());
  if (pixelFor(v) == pixelFor(value())) return;  // same pixel: skip the repaint
  const QSignalBlocker block(this);
  setValue(v);
}

int SeekSlider::pixelFor(int v) const {
  return QStyle::sliderPositionFromValue(minimum(), maximum(), v, width());
}

int SeekSlider::valueAt(int x) const {
  QStyleOptionSlider opt;
  initStyleOption(&opt);
  const QRect groove = style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderGroove, this);
  const QRect handle = style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, this);
  const int span = qMax(1, groove.width() - handle.width());
  const int pos = x - groove.x() - handle.width() / 2;
  return QStyle::sliderValueFromPosition(minimum(), maximum(), qBound(0, pos, span), span);
}

// What a press at `pos` seeks to. Nothing on the handle: that only takes hold of it.
std::optional<int> SeekSlider::clickTarget(const QPointF& pos) const {
  QStyleOptionSlider opt;
  initStyleOption(&opt);
  const QRect handle =
      style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, this);
  if (maximum() <= 0 || handle.contains(pos.toPoint())) return std::nullopt;
  return valueAt(qRound(pos.x()));
}

void SeekSlider::updateHover() {
  if (!hover_ || (isSliderDown() && !dragging_)) return;  // pressed: still the time clicked
  double seconds = position_;  // on the handle, where a click changes nothing
  if (dragging_) {
    seconds = sliderPosition() / 1000.0;
  } else if (const std::optional<int> target = clickTarget(*hover_)) {
    seconds = *target / 1000.0;
  }
  emit hovered(seconds, qBound(0, qRound(hover_->x()), width() - 1));
}

void SeekSlider::endHover() {
  if (!hover_) return;
  hover_.reset();
  emit hoverEnded();
}

bool SeekSlider::event(QEvent* event) {
  const bool handled = QSlider::event(event);
  switch (event->type()) {
    case QEvent::Leave:
      if (!isSliderDown()) endHover();  // a drag may go anywhere
      break;
    case QEvent::MouseButtonRelease:
      if (!rect().contains(static_cast<QMouseEvent*>(event)->position().toPoint())) endHover();
      break;
    case QEvent::EnabledChange:
      if (!isEnabled()) endHover();
      break;
    case QEvent::Hide:
    case QEvent::Move:
    case QEvent::Resize: endHover(); break;  // no longer under the mouse, or not where it was
    default: break;
  }
  return handled;
}

void SeekSlider::mouseMoveEvent(QMouseEvent* event) {
  QSlider::mouseMoveEvent(event);
  event->accept();  // QSlider ignores plain moves; the window has nothing to do with them
  if (maximum() <= 0) return;
  hover_ = event->position();
  updateHover();
}

void SeekSlider::mousePressEvent(QMouseEvent* event) {
  dragging_ = false;
  pressValue_ = value();
  const std::optional<int> target = clickTarget(event->position());
  if (event->button() == Qt::LeftButton && target) {
    {
      const QSignalBlocker block(this);
      setValue(*target);
    }
    pressValue_ = *target;
    emit seekRequested(*target / 1000.0, true);
  }
  QSlider::mousePressEvent(event);  // lets a drag continue from the new handle position
}

// QSlider would swallow the wheel and nudge the handle without seeking; the window turns it into
// volume, as everywhere else.
void SeekSlider::wheelEvent(QWheelEvent* event) { event->ignore(); }

}  // namespace chobi
