// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include <QElapsedTimer>
#include <QIcon>
#include <QMenu>

class QLabel;
class QToolButton;

namespace chobi {

// A popup menu on frosted glass (items are drawn by Style). Entries with a submenu sit together
// on an inset card.
class GlassMenu final : public QMenu {
  Q_OBJECT

 public:
  static constexpr int kPadding = 6;
  static constexpr int kRadius = 20;

  explicit GlassMenu(QWidget* parent = nullptr);
  GlassMenu(const QString& title, QWidget* parent);

  // Opens centred above `anchor` (global coordinates), without blocking.
  void popupAbove(const QRect& anchor, int gap);
  // Moves the rows together if the menu would be taller than this. If it still is, it scrolls.
  void fitInto(int height);
  // Whether the menu closed just now: the click that closes it must not open it again.
  bool justClosed() const;

 protected:
  void paintEvent(QPaintEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;

 private:
  void init();

  QElapsedTimer closed_;
};

// A row of large buttons at the top of a menu, for its most used entries.
class MenuTiles final : public QWidget {
  Q_OBJECT

 public:
  struct Tile {
    QIcon icon;
    QString label;
    QString shortcut;
  };

  explicit MenuTiles(std::vector<Tile> tiles, QWidget* parent = nullptr);

  QSize sizeHint() const override;

 signals:
  void triggered(int index);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void leaveEvent(QEvent* event) override;
  void focusInEvent(QFocusEvent* event) override;
  void focusOutEvent(QFocusEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;

 private:
  QRect tileRect(int index) const;
  int tileAt(const QPoint& pos) const;
  void setCurrent(int index);

  std::vector<Tile> tiles_;
  int current_ = -1;
  int pressed_ = -1;
};

// A menu row for a value changed in steps: − value +, and a button back to normal. The menu stays
// open. By keyboard: left and right step, Enter goes back to normal.
class MenuStepper final : public QWidget {
  Q_OBJECT

 public:
  // `widest` is the longest value to make room for, so the row never changes its width.
  MenuStepper(const QString& label, const QString& lessTip, const QString& moreTip,
              const QString& widest, QWidget* parent = nullptr);

  void setValue(const QString& text, bool normal);
  QString value() const;

 signals:
  void stepped(int direction);  // -1 or +1
  void resetRequested();

 protected:
  void paintEvent(QPaintEvent* event) override;
  void focusInEvent(QFocusEvent* event) override;
  void focusOutEvent(QFocusEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;

 private:
  QLabel* value_;
  QToolButton* reset_;
};

}  // namespace chobi
