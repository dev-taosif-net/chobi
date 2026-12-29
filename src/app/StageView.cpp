// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/StageView.h"

#include <QPainter>
#include <QPaintEvent>
#include <QRadialGradient>

#include "app/Icons.h"
#include "app/Theme.h"

namespace chobi {
namespace {

constexpr int kSpinner = 48;
constexpr int kSpinMs = 33;
constexpr QSize kBusyPanel(188, 72);

void glow(QPainter* p, QPointF centre, QSizeF radii, QColor color) {
  p->save();
  p->translate(centre);
  p->scale(radii.width(), radii.height());
  QRadialGradient g(QPointF(0, 0), 1);
  const qreal alpha = color.alphaF();
  g.setColorAt(0, color);
  color.setAlphaF(static_cast<float>(alpha * 0.38));
  g.setColorAt(0.5, color);
  color.setAlphaF(0);
  g.setColorAt(1, color);
  p->fillRect(QRectF(-1, -1, 2, 2), g);
  p->restore();
}

void paintBackdrop(QPainter* p, const QSizeF& size) {
  QLinearGradient base(0, 0, size.width(), size.height());
  base.setColorAt(0, QColor(0x10, 0x19, 0x22));
  base.setColorAt(1, QColor(0x15, 0x22, 0x2c));
  p->fillRect(QRectF(QPointF(0, 0), size), base);
  glow(p, {size.width() * 0.84, 0}, {size.width() * 0.62, size.height()},
       QColor(0x17, 0x94, 0x8d, 158));
  glow(p, {size.width() * 0.06, size.height()}, {size.width() * 0.42, size.height() * 0.7},
       QColor(0xc9, 0x8a, 0x35, 66));
}

}  // namespace

StageView::StageView(QWidget* parent) : QWidget(parent) {
  setAttribute(Qt::WA_TransparentForMouseEvents);
  spin_.setInterval(kSpinMs);
  connect(&spin_, &QTimer::timeout, this, [this] {
    angle_ = (angle_ + 12) % 360;
    update(spinnerRect().adjusted(-2, -2, 2, 2));
  });
}

void StageView::showIdle() { setMode(Mode::Idle, {}, {}); }

void StageView::showBusy(const QString& text, bool overVideo) {
  setMode(overVideo ? Mode::BusyOverVideo : Mode::Busy, text, {});
}

void StageView::showError(const QString& title, const QString& reason) {
  setMode(Mode::Error, title, reason);
}

void StageView::setMode(Mode mode, const QString& title, const QString& detail) {
  mode_ = mode;
  title_ = title;
  detail_ = detail;
  setAccessibleName(text());
  // Not WA_OpaquePaintEvent, even where it is true: over an OpenGL widget, Qt then leaves this one
  // out when the whole window is redrawn, and the window turns black.
  show();
  const bool busy = mode_ == Mode::Busy || mode_ == Mode::BusyOverVideo;
  if (busy && isVisible()) {
    spin_.start();
  } else {
    spin_.stop();
  }
  update();
  emit changed();
}

QString StageView::text() const {
  return detail_.isEmpty() ? title_ : title_ + QStringLiteral("\n\n") + detail_;
}

bool StageView::hidesVideo() const { return mode_ != Mode::BusyOverVideo; }

void StageView::setBottomInset(int pixels) {
  if (pixels == bottomInset_) return;
  bottomInset_ = pixels;
  update();
}

void StageView::setStart(const StartLayout& layout) {
  if (layout == start_) return;
  start_ = layout;
  update();
}

void StageView::setDropTarget(bool on) {
  if (on == dropTarget_) return;
  dropTarget_ = on;
  pictures_ = QPixmap();
  update();
}

QString StageView::hint() { return tr("or drop one here"); }

QFont StageView::hintFont() { return theme::font(14); }

void StageView::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  if (mode_ == Mode::Busy || mode_ == Mode::BusyOverVideo) spin_.start();
  emit changed();
}

void StageView::hideEvent(QHideEvent* event) {
  QWidget::hideEvent(event);
  spin_.stop();
  pictures_ = QPixmap();
  emit changed();
}

QRect StageView::area() const {
  const int side = width() < 560 ? 12 : 18;
  return rect().adjusted(side, side, -side, -side - bottomInset_);
}

QRect StageView::spinnerRect() const {
  if (mode_ == Mode::BusyOverVideo) {
    QRect panel(QPoint(0, 0), kBusyPanel);
    panel.moveCenter(area().center());
    return {panel.x() + 20, panel.center().y() - 15, 32, 32};
  }
  const QPoint c = area().center();
  return {c.x() - kSpinner / 2, c.y() - kSpinner / 2 - 24, kSpinner, kSpinner};
}

void StageView::paintEvent(QPaintEvent*) {
  QPainter p(this);
  if (hidesVideo()) paintBackdrop(&p, size());
  p.setRenderHint(QPainter::Antialiasing);
  switch (mode_) {
    case Mode::Idle: paintIdle(&p); break;
    case Mode::Busy:
    case Mode::BusyOverVideo: paintBusy(&p); break;
    case Mode::Error: paintError(&p); break;
  }
}

void StageView::paintIdle(QPainter* p) {
  if (dropTarget_) {
    // Just outside the space, where the list doesn't cover it.
    QPen line(theme::kAccent, 2);
    QColor fill = theme::kAccent;
    fill.setAlpha(16);
    p->setPen(line);
    p->setBrush(fill);
    p->drawRoundedRect(QRectF(start_.space).adjusted(-5, -5, 5, 5), 24, 24);
  }
  if (!start_.picture.isEmpty()) {
    // Painted in few sizes and scaled down a little from those: it takes too long for every step of
    // resizing the window or going fullscreen.
    int height = kMaxPictureHeight;
    while (height / 2 >= start_.picture.height()) height /= 2;
    const QSize pixels = kPictureShape * (height * devicePixelRatioF() / kPictureShape.height());
    if (pictures_.size() != pixels) {
      pictures_ = QPixmap(pixels);
      pictures_.fill(Qt::transparent);
      QPainter painter(&pictures_);
      paintPictures(&painter, QRectF(QPointF(0, 0), pixels), dropTarget_);
    }
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    p->drawPixmap(start_.picture, pictures_);
  }
  if (dropTarget_ && !start_.button.isEmpty()) {
    p->setFont(theme::font(20, QFont::Medium));
    p->setPen(theme::kText);
    QRect line = start_.button.united(start_.hint);
    line.setLeft(line.center().x() - 150);
    line.setWidth(300);
    p->drawText(line, Qt::AlignCenter | Qt::TextSingleLine, tr("Drop to play"));
  } else if (!dropTarget_ && !start_.hint.isEmpty()) {
    p->setFont(hintFont());
    p->setPen(theme::kDimText);
    p->drawText(start_.hint, Qt::AlignCenter | Qt::TextSingleLine, hint());
  }
}

void StageView::paintBusy(QPainter* p) {
  const QRect ring = spinnerRect();
  const qreal pen = ring.width() / 12.0;
  if (mode_ == Mode::BusyOverVideo) {
    QRect panel(QPoint(0, 0), kBusyPanel);
    panel.moveCenter(area().center());
    theme::paintGlass(p, panel, 24, theme::kDialogTint);
    p->setFont(theme::font(16, QFont::Medium));
    p->setPen(theme::kText);
    p->drawText(panel.adjusted(66, 0, -16, 0), Qt::AlignLeft | Qt::AlignVCenter, title_);
  } else {
    p->setFont(theme::font(20));
    p->setPen(theme::kText);
    p->drawText(QRect(area().x(), ring.bottom() + 20, area().width(), 28), Qt::AlignCenter, title_);
  }
  const QRectF circle = QRectF(ring).adjusted(pen, pen, -pen, -pen);
  p->setBrush(Qt::NoBrush);
  p->setPen(QPen(theme::kTrack, pen));
  p->drawEllipse(circle);
  p->setPen(QPen(theme::kAccent, pen, Qt::SolidLine, Qt::RoundCap));
  p->drawArc(circle, (90 - angle_) * 16, -100 * 16);
}

void StageView::paintError(QPainter* p) {
  const QRect space = area();
  const bool small = space.width() < 560 || space.height() < kErrorHeight;
  const int padX = small ? 20 : 48, padY = small ? 14 : 36;
  int disc = small ? 32 : 48, gap = small ? 10 : 20;
  const QFont titleFont = theme::font(small ? 16 : 20, QFont::Medium);
  const QFont detailFont = theme::font(small ? 13 : 14);
  constexpr int kWrap = Qt::AlignHCenter | Qt::TextWrapAnywhere;
  constexpr int kWrapWords = Qt::AlignHCenter | Qt::TextWordWrap;

  const int maxText = qMin(space.width() - 2 * padX, 640);
  // A file name can be one long word: break it anywhere if it doesn't fit otherwise.
  const QFontMetrics tm(titleFont), dm(detailFont);
  const QRect bounds(0, 0, maxText, 10000);
  QRect title = tm.boundingRect(bounds, kWrapWords, title_);
  int titleFlags = kWrapWords;
  if (title.width() > maxText) {
    title = tm.boundingRect(bounds, kWrap, title_);
    titleFlags = kWrap;
  }
  const QRect detail = dm.boundingRect(bounds, kWrapWords, detail_);
  const int textWidth = qMin(maxText, qMax(title.width(), detail.width()) + 2);
  const int words = title.height() + 6 + detail.height();
  if (2 * padY + disc + gap + words > space.height()) disc = gap = 0;
  QRect card(0, 0, qMax(textWidth + 2 * padX, small ? 0 : 480),
             2 * padY + disc + gap + words);
  card.moveCenter(space.center());
  theme::paintGlass(p, card, 20, theme::kBarTint);

  int y = card.y() + padY;
  if (disc > 0) {
    const QRect badge(card.center().x() - disc / 2, y, disc, disc);
    p->setPen(Qt::NoPen);
    p->setBrush(theme::kDanger);
    p->drawEllipse(badge);
    QRect mark(0, 0, disc / 2 + 2, disc / 2 + 2);
    mark.moveCenter(badge.center());
    glyphIcon(Glyph::Alert, theme::kText).paint(p, mark);
  }
  y += disc + gap;
  p->setFont(titleFont);
  p->setPen(theme::kText);
  p->drawText(QRect(card.center().x() - maxText / 2, y, maxText, title.height()), titleFlags,
              title_);
  y += title.height() + 6;
  p->setFont(detailFont);
  p->setPen(theme::kDimText);
  p->drawText(QRect(card.center().x() - maxText / 2, y, maxText, detail.height()), kWrapWords,
              detail_);
}

}  // namespace chobi
