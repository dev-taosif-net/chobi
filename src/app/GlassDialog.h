// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDialog>

class QLabel;
class QPushButton;
class QVBoxLayout;

namespace chobi {

// A frameless glass panel with a title and a close button; drag it by any empty spot.
class GlassDialog : public QDialog {
  Q_OBJECT

 public:
  static constexpr int kRadius = 20;
  static constexpr int kMargin = 24;

  GlassDialog(const QString& title, QWidget* parent);

 protected:
  QVBoxLayout* contents() const { return contents_; }  // below the title
  QPushButton* makeButton(const char* name, const QString& text);
  QLabel* makeNote(int pixelSize, const QString& text);
  int roomOnScreen() const;  // the height a dialog may have here

  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;

 private:
  QVBoxLayout* contents_;
};

}  // namespace chobi
