// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/TitleBar.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QTextDocument>
#include <QToolButton>

#include "app/Icons.h"
#include "app/Theme.h"

namespace chobi {
namespace {

QToolButton* makeButton(QWidget* parent, Glyph glyph) {
  auto* b = new QToolButton(parent);
  b->setFocusPolicy(Qt::NoFocus);
  b->setAutoRaise(true);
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
  minimize_ = makeButton(this, Glyph::Minimize);
  close_ = makeButton(this, Glyph::Close);
  close_->setObjectName(QStringLiteral("close"));
  close_->setProperty("danger", true);
  retranslate();

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(20, 5, 5, 5);
  layout->setSpacing(4);
  layout->addWidget(titleLabel_, 1);
  layout->addWidget(minimize_);
  layout->addWidget(close_);

  connect(minimize_, &QToolButton::clicked, this, &TitleBar::minimizeClicked);
  connect(close_, &QToolButton::clicked, this, &TitleBar::closeClicked);
}

void TitleBar::retranslate() {
  for (const auto& [button, tip] :
       {std::pair{minimize_, tr("Minimize")}, std::pair{close_, tr("Close")}}) {
    button->setToolTip(tip);
    button->setAccessibleName(tip);
  }
}

void TitleBar::changeEvent(QEvent* event) {
  if (event->type() == QEvent::LanguageChange) retranslate();
  GlassPanel::changeEvent(event);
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
