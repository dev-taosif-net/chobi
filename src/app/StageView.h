// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTimer>
#include <QWidget>

namespace chobi {

// What the window shows when there is no picture to show: an empty frame, loading and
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
  void setFrameVisible(bool visible);  // the dashed one around the empty stage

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
  bool frameVisible_ = true;
  QTimer spin_;
  int angle_ = 0;
};

}  // namespace chobi
