// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/TitleBar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QTextDocument>
#include <QToolButton>

#include "app/Icons.h"
#include "app/Theme.h"

namespace chobi {
namespace {

QToolButton* makeButton(QWidget* parent, const QString& tip, Glyph glyph) {
  auto* b = new QToolButton(parent);
  b->setFocusPolicy(Qt::NoFocus);
  b->setAutoRaise(true);
  b->setToolTip(tip);
  b->setAccessibleName(tip);
  b->setProperty("round", true);
  b->setFixedSize(34, 34);
  b->setIconSize({18, 18});
  b->setIcon(glyphIcon(glyph, theme::kText));
  return b;
}

}  // namespace

TitleBar::TitleBar(QWidget* parent) : GlassPanel(parent) {
  setRadius(kHeight / 2.0);
  titleLabel_ = new QLabel(this);
  titleLabel_->setFont(theme::font(14, QFont::Medium));
  // The title comes out of the file. As rich text, "<img src=...>" in it would make Qt open that
  // path, on Windows also one on somebody else's server.
  titleLabel_->setTextFormat(Qt::PlainText);
  // Long titles are elided instead of widening the bar.
  titleLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  auto* minimize = makeButton(this, tr("Minimize"), Glyph::Minimize);
  auto* exitFullscreen = makeButton(this, tr("Exit fullscreen (F)"), Glyph::ExitFullscreen);
  auto* close = makeButton(this, tr("Close"), Glyph::Close);
  close->setObjectName(QStringLiteral("close"));
  close->setProperty("danger", true);

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(20, 5, 5, 5);
  layout->setSpacing(4);
  layout->addWidget(titleLabel_, 1);
  layout->addWidget(minimize);
  layout->addWidget(exitFullscreen);
  layout->addWidget(close);

  connect(minimize, &QToolButton::clicked, this, &TitleBar::minimizeClicked);
  connect(exitFullscreen, &QToolButton::clicked, this, &TitleBar::exitFullscreenClicked);
  connect(close, &QToolButton::clicked, this, &TitleBar::closeClicked);
}

void TitleBar::setTitle(const QString& title) {
  title_ = title;
  titleLabel_->setToolTip(Qt::mightBeRichText(title) ? Qt::convertFromPlainText(title) : title);
  updateTitleText();
}

void TitleBar::resizeEvent(QResizeEvent* event) {
  GlassPanel::resizeEvent(event);
  updateTitleText();  // the layout has already given the label its new width
}

void TitleBar::updateTitleText() {
  titleLabel_->setText(
      titleLabel_->fontMetrics().elidedText(title_, Qt::ElideRight, titleLabel_->width()));
}

}  // namespace chobi
