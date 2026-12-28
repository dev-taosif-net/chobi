// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/SeekHint.h"

#include <QEvent>
#include <QPainter>
#include <QPainterPath>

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
constexpr QSize kPictureBox(224, 126);
constexpr int kPictureEdge = 6;
constexpr int kPictureRadius = 9;
constexpr int kPicturesKept = 8 * 1024;  // kilobytes
constexpr int kRoomAbove = 8;            // at least this much of the window stays free above it

QFont chapterFont() { return theme::font(13); }

}  // namespace

SeekHint::SeekHint(ControlsBar* bar)
    : GlassPanel(bar->parentWidget()),
      bar_(bar),
      slider_(bar->seekSlider()),
      pictures_(kPicturesKept) {
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setFont(theme::font(14, QFont::Medium));
  hide();
  connect(slider_, &SeekSlider::hovered, this, &SeekHint::showTime);
  connect(slider_, &SeekSlider::hoverEnded, this, &SeekHint::endHover);
  bar_->installEventFilter(this);
}

void SeekHint::endHover() {
  hide();
  picture_ = QImage();  // the next one is somewhere else
}

void SeekHint::setPicturesOn(bool on) {
  if (on == picturesOn_) return;
  picturesOn_ = on;
  picturesFailed_ = false;
  pictures_.clear();
  picture_ = QImage();
  if (isVisible()) showTime(seconds_, x_);
}

void SeekHint::setPictureAspect(double aspect) {
  if (aspect == aspect_) return;
  aspect_ = aspect;
  if (isVisible()) showTime(seconds_, x_);
}

void SeekHint::addPicture(double seconds, const QImage& picture) {
  if (!picturesOn_) return;
  if (picture.isNull()) {
    picturesFailed_ = true;
    if (isVisible()) showTime(seconds_, x_);
    return;
  }
  pictures_.insert(qRound(seconds * 1000), new QImage(picture),
                   static_cast<int>(picture.sizeInBytes() / 1024) + 1);
  if (area_.isEmpty() || !isVisible()) return;
  // Maybe not of the very place the mouse is at by now, but nearer than the one before.
  picture_ = picture;
  update();
}

// Empty if there is none to show: while the handle is dragged, the video itself does.
QSize SeekHint::pictureSize() const {
  if (!picturesOn_ || picturesFailed_ || slider_->isSliderDown()) return {};
  const QSizeF shape(aspect_ > 0 ? aspect_ : 16.0 / 9, 1);
  const QSize size = shape.scaled(kPictureBox, Qt::KeepAspectRatio).toSize().expandedTo({24, 24});
  const int height = size.height() + kPictureEdge + kChapterLine + kHeight;
  if (bar_->y() - kGap - height < kRoomAbove || size.width() + 2 * kPictureEdge > bar_->width()) {
    return {};
  }
  return size;
}

void SeekHint::wantPicture(double seconds) {
  if (const QImage* known = pictures_.object(qRound(seconds * 1000))) {
    picture_ = *known;
    update();
    return;
  }
  emit pictureWanted(seconds, (QSizeF(kPictureBox) * devicePixelRatioF()).toSize());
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
  area_ = pictureSize();
  // As wide as this video's longest time, so the edges don't jump between 9:59 and 10:00.
  QString widest = QString::fromStdString(core::formatTime(duration, hours));
  for (QChar& c : widest) {
    if (c.isDigit()) c = QLatin1Char('0');
  }
  const int textWidth =
      qMax(fontMetrics().horizontalAdvance(widest), chapterMetrics.horizontalAdvance(chapter));
  const bool picture = !area_.isEmpty();
  resize(qMax(textWidth + 2 * kPadding, picture ? area_.width() + 2 * kPictureEdge : 0),
         kHeight + (chapter.isEmpty() ? 0 : kChapterLine) +
             (picture ? area_.height() + kPictureEdge : 0));
  setRadius(picture ? kPictureRadius + kPictureEdge - 1 : chapter.isEmpty() ? kHeight / 2.0 : 12);
  const bool moved = isHidden() || seconds != seconds_;
  seconds_ = seconds;
  x_ = x;
  place();
  if (isHidden()) {
    show();
    raise();
  }
  if (picture && (moved || picture_.isNull())) wantPicture(seconds);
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
  int top = 5;
  if (!area_.isEmpty()) {
    const QRect area(QPoint((width() - area_.width()) / 2, kPictureEdge), area_);
    QPainterPath shape;
    shape.addRoundedRect(area, kPictureRadius, kPictureRadius);
    painter.save();
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    painter.setClipPath(shape);
    painter.fillRect(area, Qt::black);
    if (!picture_.isNull()) {
      // In the shape the video is shown in, which the user may have changed. If that is unknown, in
      // its own.
      QRect target = area;
      if (aspect_ <= 0) {
        target.setSize(picture_.size().scaled(area_, Qt::KeepAspectRatio));
        target.moveCenter(area.center());
      }
      painter.drawImage(target, picture_);
    }
    painter.restore();
    top = height() - kHeight - kChapterLine + 3;
  }
  if (chapter_.isEmpty()) return;
  painter.setFont(chapterFont());
  painter.setPen(theme::kDimText);
  painter.drawText(QRect(0, top, width(), kChapterLine), Qt::AlignCenter, chapter_);
}

bool SeekHint::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::Move && isVisible()) place();
  return GlassPanel::eventFilter(watched, event);
}

}  // namespace chobi
