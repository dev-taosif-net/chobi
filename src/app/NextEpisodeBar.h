// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTimer>

#include "app/GlassPanel.h"

class QPushButton;

namespace chobi {

// Notice at the end of an episode: "Next: <name>" with a countdown, Play now and Cancel. Like the
// update bar, its buttons never take keyboard focus, so the player's shortcuts keep working.
class NextEpisodeBar final : public GlassPanel {
  Q_OBJECT

 public:
  static constexpr int kSeconds = 5;

  explicit NextEpisodeBar(QWidget* parent = nullptr);

  void start(const QString& name);  // shows it; playRequested() follows unless stop() is called
  void stop();

  QString text() const { return text_; }
  int secondsLeft() const { return left_; }
  QSize preferredSize(int maxWidth) const;  // two rows when there is no room for one

 signals:
  void playRequested();  // Play now, or the countdown ran out. Already hidden.

 protected:
  void paintEvent(QPaintEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;
  void changeEvent(QEvent* event) override;

 private:
  void tick();
  void play();
  int buttonsWidth() const;

  QTimer timer_;
  int left_ = 0;
  QString text_;
  QRect textRect_;
  QPushButton* play_;
  QPushButton* cancel_;
};

}  // namespace chobi
