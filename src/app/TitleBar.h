// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/GlassPanel.h"

class QLabel;

namespace chobi {

// Bar at the top for fullscreen, where the window's own title bar is gone: the video's title and the
// window buttons. MainWindow shows and hides it together with the control bar.
class TitleBar final : public GlassPanel {
  Q_OBJECT

 public:
  static constexpr int kHeight = 44;

  explicit TitleBar(QWidget* parent = nullptr);

  void setTitle(const QString& title);

 signals:
  void minimizeClicked();
  void exitFullscreenClicked();
  void closeClicked();

 protected:
  void resizeEvent(QResizeEvent* event) override;

 private:
  void updateTitleText();

  QLabel* titleLabel_;
  QString title_;
};

}  // namespace chobi
