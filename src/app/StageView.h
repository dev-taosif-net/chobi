// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPixmap>
#include <QTimer>
#include <QWidget>

#include "app/StartScreen.h"

namespace chobi {

// What the window shows when there is no picture to show: the start screen, loading and
// buffering indicators, and errors. Lies over the video and lets the mouse through.
class StageView final : public QWidget {
  Q_OBJECT

 public:
  explicit StageView(QWidget* parent = nullptr);

  void showIdle();
  void showBusy(const QString& text, bool overVideo);
  void showError(const QString& title, const QString& reason);

  static constexpr int kErrorHeight = 230;  // enough for an error in its normal size

  // Everything on show as plain text.
  QString text() const;
  bool hidesVideo() const;  // whether the picture is covered completely
  // Space at the bottom taken by the controls.
  void setBottomInset(int pixels);
  void setStart(const StartLayout& layout);  // which parts of the start screen go where
  void setDropTarget(bool on);               // while a file is held over the window

  // The line below the "Open video" button.
  static QString hint();
  static QFont hintFont();

 signals:
  void changed();

 protected:
  void paintEvent(QPaintEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;

 private:
  enum class Mode { Idle, Busy, BusyOverVideo, Error };
  void setMode(Mode mode, const QString& title, const QString& detail);
  void paintIdle(QPainter* painter);
  void paintBusy(QPainter* painter);
  void paintError(QPainter* painter);
  QRect area() const;
  QRect spinnerRect() const;

  Mode mode_ = Mode::Idle;
  QString title_;
  QString detail_;
  int bottomInset_ = 0;
  StartLayout start_;
  bool dropTarget_ = false;
  QPixmap pictures_;  // as last painted; null: paint them again
  QTimer spin_;
  int angle_ = 0;
};

}  // namespace chobi
