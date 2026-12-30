// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ShortcutsDialog.h"

#include <algorithm>

#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

#include "app/Theme.h"
#include "core/Shortcuts.h"
#include "core/Text.h"

namespace chobi {
namespace {

constexpr int kRow = 28;
constexpr int kColumnGap = 36;

// The keys of one line, each on a cap of its own.
class KeyCaps final : public QWidget {
 public:
  KeyCaps(const QString& keys, QWidget* parent)
      : QWidget(parent), keys_(keys.split(QStringLiteral("  "), Qt::SkipEmptyParts)) {
    setAccessibleName(keys);
    int width = 0;
    for (const QString& key : keys_) width += capWidth(key) + kGap;
    setFixedSize(std::max(0, width - kGap), kRow);
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setFont(theme::font(12, QFont::Medium));
    int x = 0;
    for (const QString& key : keys_) {
      const QRectF cap(x + 0.5, 3.5, capWidth(key) - 1, kRow - 7);
      p.setPen(QPen(theme::kLine, 1));
      p.setBrush(theme::kInset);
      p.drawRoundedRect(cap, 6, 6);
      p.setPen(theme::kText);
      p.drawText(cap, Qt::AlignCenter, key);
      x += capWidth(key) + kGap;
    }
  }

 private:
  static constexpr int kGap = 5;

  static int capWidth(const QString& key) {
    return std::max(kRow - 6,
                    QFontMetrics(theme::font(12, QFont::Medium)).horizontalAdvance(key) + 14);
  }

  QStringList keys_;
};

QString text(const char* english) { return QString::fromStdString(core::tr(english)); }

}  // namespace

ShortcutsDialog::ShortcutsDialog(QWidget* parent)
    : GlassDialog(text("Keyboard shortcuts"), parent) {
  setObjectName(QStringLiteral("ShortcutsDialog"));
  auto* page = new QWidget;
  auto* columns = new QHBoxLayout(page);
  columns->setContentsMargins(0, 0, 0, 0);
  columns->setSpacing(kColumnGap);

  // Side by side, always the next group into the shorter column.
  struct Column {
    QGridLayout* grid;
    int rows = 0;
  } sides[2];
  for (Column& side : sides) {
    auto* layout = new QVBoxLayout;
    side.grid = new QGridLayout;
    side.grid->setHorizontalSpacing(18);
    side.grid->setVerticalSpacing(0);
    side.grid->setColumnStretch(0, 1);
    layout->addLayout(side.grid);
    layout->addStretch();
    columns->addLayout(layout, 1);
  }
  for (const core::ShortcutGroup& group : core::shortcutGroups()) {
    Column& side = sides[1].rows < sides[0].rows ? sides[1] : sides[0];
    auto* title = new QLabel(text(group.title), page);
    title->setFont(theme::font(13, QFont::Medium));
    QPalette accent = title->palette();
    accent.setColor(QPalette::WindowText, theme::kAccentText);
    title->setPalette(accent);
    title->setContentsMargins(0, side.rows > 0 ? 14 : 0, 0, 4);
    side.grid->addWidget(title, side.rows++, 0, 1, 2);
    for (const core::Shortcut& shortcut : group.shortcuts) {
      auto* what = new QLabel(text(shortcut.text), page);
      what->setFont(theme::font(13));
      side.grid->addWidget(what, side.rows, 0);
      side.grid->addWidget(new KeyCaps(QString::fromUtf8(shortcut.keys), page), side.rows++, 1,
                           Qt::AlignRight);
    }
  }

  auto* scroll = new QScrollArea(this);  // for a screen that isn't high enough
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setWidget(page);
  scroll->setWidgetResizable(true);
  scroll->viewport()->setAutoFillBackground(false);
  page->setAutoFillBackground(false);
  contents()->addWidget(scroll);

  const QSize wanted = page->sizeHint();
  const int around = sizeHint().height() - scroll->sizeHint().height();
  const int height = std::min(wanted.height(), std::max(120, roomOnScreen() - around));
  const int bar =
      height < wanted.height() ? scroll->verticalScrollBar()->sizeHint().width() + 8 : 0;
  scroll->setFixedSize(wanted.width() + bar, height);
  layout()->setSizeConstraint(QLayout::SetFixedSize);
}

void ShortcutsDialog::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Question || event->key() == Qt::Key_F1) return reject();
  GlassDialog::keyPressEvent(event);
}

}  // namespace chobi
