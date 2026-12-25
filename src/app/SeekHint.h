// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

#include "app/GlassPanel.h"

namespace chobi {

class ControlsBar;
class SeekSlider;

// The time under the mouse, just above the control bar while the mouse is over its seek bar.
// Lives beside the bar, not in it, and looks after itself. Everything but the text goes by
// size(), so the panel can grow.
class SeekHint final : public GlassPanel {
  Q_OBJECT

 public:
  explicit SeekHint(ControlsBar* bar);

  QString text() const { return text_; }

 protected:
  void paintEvent(QPaintEvent* event) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void showTime(double seconds, int x);
  void place();

  ControlsBar* bar_;
  SeekSlider* slider_;
  QString text_;
  int x_ = 0;  // of the mouse, on the slider
};

}  // namespace chobi
