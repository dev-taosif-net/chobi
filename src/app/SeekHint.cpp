// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/SeekHint.h"

#include <QEvent>
#include <QPainter>

#include "app/ControlsBar.h"
#include "app/SeekSlider.h"
#include "app/Theme.h"
#include "core/Chapter.h"
#include "core/TimeFormat.h"

namespace chobi {
namespace {

constexpr int kHeight = 28;
constexpr int kPadding = 12;
constexpr int kGap = 8;  // between the hint and the bar
constexpr int kChapterLine = 20;  // added above the time
constexpr int kMaxChapterWidth = 320;

QFont chapterFont() { return theme::font(13); }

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
  const QFontMetrics chapterMetrics(chapterFont());
  QString chapter;
  if (const auto index = core::chapterAt(slider_->chapters(), seconds)) {
    chapter = chapterMetrics.elidedText(
        QString::fromStdString(core::chapterName(slider_->chapters(), *index)), Qt::ElideRight,
        qMin(kMaxChapterWidth, bar_->width() - 2 * kPadding));
  }
  if (text != text_ || chapter != chapter_) {
    text_ = text;
    chapter_ = chapter;
    update();
  }
  // As wide as this video's longest time, so the edges don't jump between 9:59 and 10:00.
  QString widest = QString::fromStdString(core::formatTime(duration, hours));
  for (QChar& c : widest) {
    if (c.isDigit()) c = QLatin1Char('0');
  }
  resize(qMax(fontMetrics().horizontalAdvance(widest), chapterMetrics.horizontalAdvance(chapter)) +
             2 * kPadding,
         kHeight + (chapter.isEmpty() ? 0 : kChapterLine));
  setRadius(chapter.isEmpty() ? kHeight / 2.0 : 12);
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
  painter.drawText(rect().adjusted(0, height() - kHeight, 0, 0), Qt::AlignCenter, text_);
  if (chapter_.isEmpty()) return;
  painter.setFont(chapterFont());
  painter.setPen(theme::kDimText);
  painter.drawText(QRect(0, 5, width(), kChapterLine), Qt::AlignCenter, chapter_);
}

bool SeekHint::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::Move && isVisible()) place();
  return GlassPanel::eventFilter(watched, event);
}

}  // namespace chobi
