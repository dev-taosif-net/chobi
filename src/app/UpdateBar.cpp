// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/UpdateBar.h"

#include <QEvent>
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
      case Mode::AppEntry:
        hide();
        emit appEntryAnswered(true);
        break;
      case Mode::Downloading: break;
    }
  });
  connect(notes_, &QPushButton::clicked, this, &UpdateBar::notesClicked);
  connect(secondary_, &QPushButton::clicked, this, [this] {
    if (mode_ == Mode::Downloading) emit cancelClicked();
    hide();
    if (mode_ == Mode::AppEntry) emit appEntryAnswered(false);
  });
  hide();
}

void UpdateBar::setMode(Mode mode) {
  mode_ = mode;
  primary_->setVisible(mode != Mode::Downloading);
  notes_->setVisible(mode == Mode::Available);
  updateTexts();
  show();
  raise();
  placeChildren();
  update();
  emit layoutChanged();
}

void UpdateBar::updateTexts() {
  notes_->setText(tr("What's new"));
  secondary_->setText(mode_ == Mode::Downloading ? tr("Cancel")
                      : mode_ == Mode::AppEntry  ? tr("No, thanks")
                                                 : tr("Later"));
  switch (mode_) {
    case Mode::Available:
      label_->setText(tr("Chobi %1 is available.").arg(detail_));
      primary_->setText(installInApp_ ? tr("Update now") : tr("Download"));
      break;
    case Mode::Downloading: label_->setText(tr("Downloading update… %1%").arg(percent_)); break;
    case Mode::Installed:
      label_->setText(tr("Chobi %1 is installed. Restart to use it; your video continues where "
                         "you left off.")
                          .arg(detail_));
      primary_->setText(tr("Restart now"));
      break;
    case Mode::Error:
      label_->setText(tr("Update failed: %1").arg(detail_));
      primary_->setText(tr("Try again"));
      break;
    case Mode::AppEntry:
      label_->setText(tr("Add Chobi to the app menu and to “Open with”?"));
      primary_->setText(tr("Add"));
      break;
  }
}

void UpdateBar::changeEvent(QEvent* event) {
  if (event->type() == QEvent::LanguageChange) {
    updateTexts();
    placeChildren();
    emit layoutChanged();
  }
  GlassPanel::changeEvent(event);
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
  // In a small window with a wide font, the space around their texts gets less.
  const int tooWide = qMax(0, buttonsWidth() - kGap - (right - 12));
  const int buttons = mode_ == Mode::Available ? 3 : mode_ == Mode::Downloading ? 1 : 2;
  for (QPushButton* b : {secondary_, primary_, notes_}) {
    if (b->isHidden()) continue;
    const int w = b->sizeHint().width() - (tooWide + buttons - 1) / buttons;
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
                      : mode_ == Mode::AppEntry  ? Glyph::Folder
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
  detail_ = version;
  installInApp_ = installInApp;
  setMode(Mode::Available);
}

void UpdateBar::showProgress(qint64 received, qint64 total) {
  const int percent = total > 0 ? static_cast<int>(received * 100 / total) : 0;
  if (percent == percent_ && mode_ == Mode::Downloading) return;
  percent_ = percent;
  if (mode_ != Mode::Downloading) {
    setMode(Mode::Downloading);
  } else {
    updateTexts();
    update();
  }
}

void UpdateBar::showInstalled(const QString& version) {
  detail_ = version;
  setMode(Mode::Installed);
}

void UpdateBar::showError(const QString& message) {
  detail_ = message;
  setMode(Mode::Error);
}

void UpdateBar::offerAppEntry() { setMode(Mode::AppEntry); }

QString UpdateBar::text() const { return label_->text(); }

}  // namespace chobi
