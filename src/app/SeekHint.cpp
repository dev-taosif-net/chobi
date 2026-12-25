// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/SeekHint.h"

#include <QEvent>
#include <QPainter>

#include "app/ControlsBar.h"
#include "app/SeekSlider.h"
#include "app/Theme.h"
#include "core/TimeFormat.h"

namespace chobi {
namespace {

constexpr int kHeight = 28;
constexpr int kPadding = 12;
constexpr int kGap = 8;  // between the hint and the bar

}  // namespace

SeekHint::SeekHint(ControlsBar* bar)
    : GlassPanel(bar->parentWidget()), bar_(bar), slider_(bar->seekSlider()) {
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setFont(theme::font(14, QFont::Medium));
  hide();
  connect(slider_, &SeekSlider::hovered, this, &SeekHint::showTime);
  connect(slider_, &SeekSlider::hoverEnded, this, &QWidget::hide);
  bar_->installEventFilter(this);
}

void SeekHint::showTime(double seconds, int x) {
  const double duration = slider_->maximum() / 1000.0;
  const bool hours = duration >= 3600;
  const QString text = QString::fromStdString(core::formatTime(seconds, hours));
  if (text != text_) {
    text_ = text;
    update();
  }
  // As wide as this video's longest time, so the edges don't jump between 9:59 and 10:00.
  QString widest = QString::fromStdString(core::formatTime(duration, hours));
  for (QChar& c : widest) {
    if (c.isDigit()) c = QLatin1Char('0');
  }
  resize(fontMetrics().horizontalAdvance(widest) + 2 * kPadding, kHeight);
  x_ = x;
  place();
  if (isHidden()) {
    show();
    raise();
  }
}

void SeekHint::place() {
  const QRect bar = bar_->geometry();
  const int centre = slider_->mapTo(parentWidget(), QPoint(x_, 0)).x();
  move(qBound(bar.left(), centre - width() / 2, bar.right() + 1 - width()),
       bar.top() - kGap - height());
}

void SeekHint::paintEvent(QPaintEvent* event) {
  GlassPanel::paintEvent(event);
  QPainter painter(this);
  painter.setPen(theme::kText);
  painter.drawText(rect(), Qt::AlignCenter, text_);
}

bool SeekHint::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::Move && isVisible()) place();
  return GlassPanel::eventFilter(watched, event);
}

}  // namespace chobi
