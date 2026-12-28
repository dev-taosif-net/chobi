// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/GlassPanel.h"

class QLabel;
class QToolButton;

namespace chobi {

// Bar at the top for fullscreen, where the window's own title bar is gone: the video's title,
// minimize and close. MainWindow shows and hides it together with the control bar, which has the
// button that leaves fullscreen.
class TitleBar final : public GlassPanel {
  Q_OBJECT

 public:
  static constexpr int kHeight = 44;

  explicit TitleBar(QWidget* parent = nullptr);

  void setTitle(const QString& title);

 signals:
  void minimizeClicked();
  void closeClicked();

 protected:
  void resizeEvent(QResizeEvent* event) override;
  void changeEvent(QEvent* event) override;

 private:
  void updateTitleText();
  void retranslate();

  QLabel* titleLabel_;
  QToolButton* minimize_;
  QToolButton* close_;
  QString title_;
};

}  // namespace chobi
