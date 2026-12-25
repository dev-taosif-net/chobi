// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/SeekSlider.h"

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QWheelEvent>

#include "app/Theme.h"

namespace chobi {
namespace {

constexpr int kMarkWidth = 2;
constexpr int kMarkHeight = 10;
constexpr int kMinMarkGap = 8;  // closer together they would only make the bar a comb
constexpr int kLoopHeight = 16;

int toMs(double seconds) { return static_cast<int>(qBound(0.0, seconds * 1000.0, 2.0e9)); }

}  // namespace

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

void SeekSlider::setChapters(const std::vector<core::Chapter>& chapters) {
  chapters_ = chapters;
  update();
  updateHover();
}

void SeekSlider::setLoop(double start, double end) {
  loopStart_ = start;
  loopEnd_ = end;
  update();
}

int SeekSlider::pixelFor(int v) const {
  return QStyle::sliderPositionFromValue(minimum(), maximum(), v, width());
}

QRect SeekSlider::handleRect() const {
  QStyleOptionSlider opt;
  initStyleOption(&opt);
  return style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, this);
}

SeekSlider::Scale SeekSlider::scale() const {
  QStyleOptionSlider opt;
  initStyleOption(&opt);
  const QRect groove = style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderGroove, this);
  const int handle = handleRect().width();
  return {groove.x() + handle / 2, qMax(1, groove.width() - handle)};
}

int SeekSlider::xFor(double seconds) const {
  const Scale s = scale();
  return s.left +
         QStyle::sliderPositionFromValue(minimum(), maximum(), toMs(seconds), s.span);
}

int SeekSlider::valueAt(int x) const {
  const Scale s = scale();
  // On a mark: that chapter's start. A pixel of a long film is many seconds wide, and its own
  // time may still belong to the chapter before.
  for (const core::Chapter& c : chapters_) {
    const int start = toMs(c.start);
    if (start <= 0 || start >= maximum()) continue;
    const int mark = s.left + QStyle::sliderPositionFromValue(minimum(), maximum(), start, s.span);
    if (mark == x) return start;
    if (mark > x) break;
  }
  return QStyle::sliderValueFromPosition(minimum(), maximum(), qBound(0, x - s.left, s.span),
                                         s.span);
}

std::vector<int> SeekSlider::chapterMarks() const {
  std::vector<int> marks;
  for (const core::Chapter& c : chapters_) {
    const int start = toMs(c.start);
    if (start <= 0 || start >= maximum()) continue;
    const int x = xFor(c.start);
    if (marks.empty() || x - marks.back() >= kMinMarkGap) marks.push_back(x);
  }
  return marks;
}

void SeekSlider::paintEvent(QPaintEvent* event) {
  const QRect handle = handleRect();
  // Marks and the handle are centred on the left edge of the pixel that seeks there.
  const auto box = [&](int x, int width, int height) {
    return QRectF(x - width / 2.0, handle.center().y() + 1 - height / 2.0, width, height);
  };
  if (maximum() > 0 && loopStart_ >= 0) {  // under the bar and its handle
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const int start = xFor(loopStart_);
    p.setBrush(theme::kAccentText);
    if (loopEnd_ >= 0) {
      const int end = qMax(xFor(loopEnd_), start + 2 * kMarkWidth);  // always two marks to see
      p.drawRect(box(end, kMarkWidth, kLoopHeight));
      p.drawRect(box(start, kMarkWidth, kLoopHeight));
      QColor band = theme::kAccentText;
      band.setAlpha(70);
      p.setBrush(band);
      const QRectF left = box(start, kMarkWidth, kLoopHeight);
      p.drawRect(QRectF(left.topRight(), box(end, kMarkWidth, kLoopHeight).bottomLeft()));
    } else {
      p.drawRect(box(start, kMarkWidth, kLoopHeight));
    }
  }
  QSlider::paintEvent(event);
  if (maximum() <= 0 || chapters_.empty()) return;
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  p.setBrush(theme::kText);
  for (int x : chapterMarks()) {
    const QRectF mark = box(x, kMarkWidth, kMarkHeight);
    if (!mark.intersects(handle)) p.drawRoundedRect(mark, 1, 1);
  }
}

// What a press at `pos` seeks to. Nothing on the handle: that only takes hold of it.
std::optional<int> SeekSlider::clickTarget(const QPointF& pos) const {
  if (maximum() <= 0 || handleRect().contains(pos.toPoint())) return std::nullopt;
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
