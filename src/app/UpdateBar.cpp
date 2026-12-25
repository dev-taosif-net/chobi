// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/UpdateBar.h"

#include <QLabel>
#include <QPainter>
#include <QPushButton>

#include "app/Icons.h"
#include "app/Theme.h"

namespace chobi {
namespace {

constexpr int kRow = 56;
constexpr int kDisc = 40;
constexpr int kTextLeft = 62;
constexpr int kEdge = 9;
constexpr int kGap = 8;
constexpr int kButtonHeight = 36;

QPushButton* makeButton(QWidget* parent) {
  auto* b = new QPushButton(parent);
  b->setFocusPolicy(Qt::NoFocus);
  b->setAutoDefault(false);
  return b;
}

}  // namespace

UpdateBar::UpdateBar(QWidget* parent) : GlassPanel(parent) {
  label_ = new QLabel(this);
  label_->setFont(theme::font(14, QFont::Medium));
  label_->setTextFormat(Qt::PlainText);
  label_->setWordWrap(true);
  notes_ = makeButton(this);
  notes_->setText(tr("What's new"));
  notes_->setProperty("plain", true);
  primary_ = makeButton(this);
  primary_->setProperty("accent", true);
  secondary_ = makeButton(this);

  connect(primary_, &QPushButton::clicked, this, [this] {
    switch (mode_) {
      case Mode::Available:
      case Mode::Error: emit installClicked(); break;
      case Mode::Installed: emit restartClicked(); break;
      case Mode::Downloading: break;
    }
  });
  connect(notes_, &QPushButton::clicked, this, &UpdateBar::notesClicked);
  connect(secondary_, &QPushButton::clicked, this, [this] {
    if (mode_ == Mode::Downloading) emit cancelClicked();
    hide();
  });
  hide();
}

void UpdateBar::setMode(Mode mode) {
  mode_ = mode;
  primary_->setVisible(mode != Mode::Downloading);
  notes_->setVisible(mode == Mode::Available);
  secondary_->setText(mode == Mode::Downloading ? tr("Cancel") : tr("Later"));
  show();
  raise();
  placeChildren();
  update();
  emit layoutChanged();
}

int UpdateBar::buttonsWidth() const {
  int width = 0;
  for (const QPushButton* b : {notes_, primary_, secondary_}) {
    if (!b->isHidden()) width += b->sizeHint().width() + kGap;
  }
  return width;
}

int UpdateBar::textHeight(int width) const {
  return label_->fontMetrics()
      .boundingRect(QRect(0, 0, width, 10000), Qt::AlignLeft | Qt::TextWordWrap, label_->text())
      .height();
}

bool UpdateBar::oneRow(int width) const {
  const int text = width - kTextLeft - buttonsWidth() - kEdge;
  return text >= 160 && textHeight(text) <= kRow - 16;
}

int UpdateBar::preferredHeight(int width) const {
  if (oneRow(width)) return kRow;
  return kGap + qMax(kDisc, textHeight(width - kTextLeft - 20)) + kGap + kButtonHeight + 10;
}

void UpdateBar::placeChildren() {
  const bool row = oneRow(width());
  setRadius(row ? kRow / 2.0 : 24);
  const int buttonTop = row ? (kRow - kButtonHeight) / 2 : height() - 10 - kButtonHeight;
  int right = width() - (row ? kEdge : 12);
  for (QPushButton* b : {secondary_, primary_, notes_}) {
    if (b->isHidden()) continue;
    const int w = b->sizeHint().width();
    right -= w;
    b->setGeometry(right, buttonTop, w, kButtonHeight);
    right -= kGap;
  }
  const int space = (row ? right : width() - 20) - kTextLeft;
  const int textRow = row ? kRow : height() - kButtonHeight - 10;
  progress_ = QRect();
  if (mode_ == Mode::Downloading) {
    // Room for "100%", so the line doesn't move while the number grows.
    const int text = label_->fontMetrics().horizontalAdvance(tr("Downloading update… %1%").arg(100)) + 2;
    label_->setGeometry(kTextLeft, 0, qMin(text, space), textRow);
    if (space - text > 80) {
      progress_ = QRect(kTextLeft + text + 16, textRow / 2 - 2, space - text - 28, 4);
    }
  } else {
    label_->setGeometry(kTextLeft, 0, space, textRow);
  }
}

void UpdateBar::resizeEvent(QResizeEvent* event) {
  GlassPanel::resizeEvent(event);
  placeChildren();
}

void UpdateBar::showEvent(QShowEvent* event) {
  GlassPanel::showEvent(event);
  emit layoutChanged();
}

void UpdateBar::hideEvent(QHideEvent* event) {
  GlassPanel::hideEvent(event);
  emit layoutChanged();
}

void UpdateBar::paintEvent(QPaintEvent* event) {
  GlassPanel::paintEvent(event);
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const bool bad = mode_ == Mode::Error;
  const QRect disc(8, 8, kDisc, kDisc);
  p.setPen(Qt::NoPen);
  p.setBrush(bad ? theme::kDanger : theme::kPressed);
  p.drawEllipse(disc);
  const Glyph glyph = bad                       ? Glyph::Alert
                      : mode_ == Mode::Installed ? Glyph::Check
                                                 : Glyph::Update;
  glyphIcon(glyph, bad ? theme::kText : theme::kAccentText).paint(&p, disc.adjusted(10, 10, -10, -10));
  if (progress_.isNull()) return;
  p.setBrush(theme::kTrack);
  p.drawRoundedRect(progress_, 2, 2);
  p.setBrush(theme::kAccent);
  QRectF done = progress_;
  done.setWidth(progress_.width() * qBound(0, percent_, 100) / 100.0);
  p.drawRoundedRect(done, 2, 2);
}

void UpdateBar::showAvailable(const QString& version, bool installInApp) {
  label_->setText(tr("Chobi %1 is available.").arg(version));
  primary_->setText(installInApp ? tr("Update now") : tr("Download"));
  setMode(Mode::Available);
}

void UpdateBar::showProgress(qint64 received, qint64 total) {
  const int percent = total > 0 ? static_cast<int>(received * 100 / total) : 0;
  label_->setText(tr("Downloading update… %1%").arg(percent));
  if (percent != percent_) {
    percent_ = percent;
    update();
  }
  if (mode_ != Mode::Downloading) setMode(Mode::Downloading);
}

void UpdateBar::showInstalled(const QString& version) {
  label_->setText(tr("Chobi %1 is installed. Restart to use it; your video continues where "
                     "you left off.").arg(version));
  primary_->setText(tr("Restart now"));
  setMode(Mode::Installed);
}

void UpdateBar::showError(const QString& message) {
  label_->setText(tr("Update failed: %1").arg(message));
  primary_->setText(tr("Try again"));
  setMode(Mode::Error);
}

QString UpdateBar::text() const { return label_->text(); }

}  // namespace chobi
