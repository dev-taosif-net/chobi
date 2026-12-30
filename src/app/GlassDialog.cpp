// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/GlassDialog.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include "app/Icons.h"
#include "app/Theme.h"

namespace chobi {

GlassDialog::GlassDialog(const QString& title, QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
  setAttribute(Qt::WA_TranslucentBackground);
  setWindowTitle(title);

  auto* name = new QLabel(title, this);
  name->setFont(theme::font(20, QFont::Medium));
  auto* close = new QToolButton(this);
  close->setObjectName(QStringLiteral("close"));
  close->setProperty("round", true);
  close->setIcon(glyphIcon(Glyph::Close, theme::kText));
  close->setIconSize({20, 20});
  close->setFixedSize(36, 36);
  close->setToolTip(tr("Close"));
  close->setAccessibleName(tr("Close"));
  close->setFocusPolicy(Qt::NoFocus);
  connect(close, &QToolButton::clicked, this, &QDialog::reject);

  auto* header = new QHBoxLayout;
  header->setContentsMargins(0, 0, -8, 0);
  header->addWidget(name, 1);
  header->addWidget(close);
  contents_ = new QVBoxLayout(this);
  contents_->setContentsMargins(kMargin, 16, kMargin, 20);
  contents_->setSpacing(0);
  contents_->addLayout(header);
  contents_->addSpacing(12);
}

QPushButton* GlassDialog::makeButton(const char* name, const QString& text) {
  auto* button = new QPushButton(text, this);
  button->setObjectName(QLatin1String(name));
  button->setAutoDefault(false);
  return button;
}

QLabel* GlassDialog::makeNote(int pixelSize, const QString& text) {
  auto* note = new QLabel(text, this);
  note->setFont(theme::font(pixelSize));
  QPalette palette = note->palette();
  palette.setColor(QPalette::WindowText, theme::kDimText);
  note->setPalette(palette);
  return note;
}

int GlassDialog::roomOnScreen() const {
  const QScreen* on = parentWidget() ? parentWidget()->screen() : screen();
  return on ? on->availableGeometry().height() - 48 : 600;  // see SettingsDialog::fitInto()
}

void GlassDialog::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  theme::paintGlass(&painter, rect(), kRadius, theme::kDialogTint);
}

void GlassDialog::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
  QDialog::mousePressEvent(event);
}

}  // namespace chobi
