// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/NextEpisodeBar.h"

#include <QEvent>
#include <QPainter>
#include <QPushButton>
#include <QTextLayout>

#include "app/Theme.h"

namespace chobi {
namespace {

constexpr int kRow = 56;
constexpr int kTwoRows = 98;  // fits above the control bar in the smallest window
constexpr int kDisc = 40;
constexpr int kTextLeft = 62;
constexpr int kEdge = 9;
constexpr int kGap = 8;
constexpr int kButtonHeight = 36;
constexpr int kMaxWidth = 560;
constexpr int kMinTextWidth = 200;  // narrower than this, the buttons get their own row

QPushButton* makeButton(QWidget* parent, const char* name, const QString& text) {
  auto* b = new QPushButton(text, parent);
  b->setObjectName(QLatin1String(name));
  b->setFocusPolicy(Qt::NoFocus);
  b->setAutoDefault(false);
  return b;
}

// How much of `text` fits on one line.
int firstLineLength(const QString& text, const QFont& font, int width, QTextOption::WrapMode wrap) {
  QTextLayout layout(text, font);
  QTextOption option;
  option.setWrapMode(wrap);
  layout.setTextOption(option);
  layout.beginLayout();
  QTextLine line = layout.createLine();
  if (line.isValid()) line.setLineWidth(width);
  layout.endLayout();
  return line.isValid() ? line.textLength() : static_cast<int>(text.size());
}

void drawTwoLines(QPainter* p, const QRect& rect, const QString& text) {
  const QFontMetrics metrics = p->fontMetrics();
  int split = firstLineLength(text, p->font(), rect.width(), QTextOption::WordWrap);
  // File names are often one long word with dots: break those anywhere.
  if (metrics.horizontalAdvance(text.left(split)) < rect.width() / 2 ||
      metrics.horizontalAdvance(text.left(split)) > rect.width()) {
    split = firstLineLength(text, p->font(), rect.width(), QTextOption::WrapAnywhere);
  }
  const QString rest = metrics.elidedText(text.mid(split), Qt::ElideRight, rect.width());
  const int lines = rest.isEmpty() ? 1 : 2;
  QRect line(rect.x(), rect.center().y() - metrics.height() * lines / 2 + 1, rect.width(),
             metrics.height());
  p->drawText(line, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, text.left(split));
  line.translate(0, metrics.height());
  p->drawText(line, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, rest);
}

}  // namespace

NextEpisodeBar::NextEpisodeBar(QWidget* parent) : GlassPanel(parent) {
  setFont(theme::font(14, QFont::Medium));
  play_ = makeButton(this, "playNext", tr("Play now"));
  play_->setProperty("accent", true);
  cancel_ = makeButton(this, "cancelNext", tr("Cancel"));
  connect(play_, &QPushButton::clicked, this, &NextEpisodeBar::play);
  connect(cancel_, &QPushButton::clicked, this, &NextEpisodeBar::stop);
  timer_.setInterval(1000);
  connect(&timer_, &QTimer::timeout, this, &NextEpisodeBar::tick);
  hide();
}

void NextEpisodeBar::changeEvent(QEvent* event) {
  if (event->type() == QEvent::LanguageChange) {
    play_->setText(tr("Play now"));
    cancel_->setText(tr("Cancel"));
  }
  GlassPanel::changeEvent(event);
}

void NextEpisodeBar::start(const QString& name) {
  text_ = tr("Next: %1").arg(name);
  setAccessibleName(text_);
  left_ = kSeconds;
  timer_.start();
  show();
  raise();
  update();
}

void NextEpisodeBar::stop() {
  timer_.stop();
  left_ = 0;
  hide();
}

void NextEpisodeBar::tick() {
  if (--left_ > 0) {
    update(kGap, kGap, kDisc, kDisc);
  } else {
    play();
  }
}

void NextEpisodeBar::play() {
  stop();
  emit playRequested();
}

int NextEpisodeBar::buttonsWidth() const {
  return play_->sizeHint().width() + kGap + cancel_->sizeHint().width();
}

QSize NextEpisodeBar::preferredSize(int maxWidth) const {
  const int space = qMin(maxWidth, kMaxWidth);
  const int text = fontMetrics().horizontalAdvance(text_) + 2;
  const int around = kTextLeft + 2 * kGap + buttonsWidth() + kEdge;
  if (space - around >= kMinTextWidth) {
    return {around + qBound(kMinTextWidth, text, space - around), kRow};
  }
  return {space, kTwoRows};
}

void NextEpisodeBar::resizeEvent(QResizeEvent* event) {
  GlassPanel::resizeEvent(event);
  const bool row = height() <= kRow;
  setRadius(row ? kRow / 2.0 : 24);
  const int top = row ? (kRow - kButtonHeight) / 2 : height() - kEdge - kButtonHeight;
  int right = width() - (row ? kEdge : 12);
  for (QPushButton* b : {cancel_, play_}) {
    const int w = b->sizeHint().width();
    right -= w;
    b->setGeometry(right, top, w, kButtonHeight);
    right -= kGap;
  }
  textRect_ = QRect(kTextLeft, kGap, (row ? right - kGap : width() - 16) - kTextLeft, kDisc);
}

void NextEpisodeBar::paintEvent(QPaintEvent* event) {
  GlassPanel::paintEvent(event);
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);

  // The seconds left, in a ring that empties with them.
  const QRect disc(kGap, kGap, kDisc, kDisc);
  const QRectF ring = QRectF(disc).adjusted(3, 3, -3, -3);
  p.setPen(QPen(theme::kTrack, 3));
  p.drawEllipse(ring);
  p.setPen(QPen(theme::kAccent, 3, Qt::SolidLine, Qt::RoundCap));
  p.drawArc(ring, 90 * 16, 360 * 16 * left_ / kSeconds);
  p.setPen(theme::kText);
  p.setFont(theme::font(14, QFont::Medium));
  p.drawText(disc, Qt::AlignCenter, QString::number(left_));
  drawTwoLines(&p, textRect_, text_);
}

}  // namespace chobi
