// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>

#include "app/GlassPanel.h"

class QLabel;
class QSlider;
class QToolButton;

namespace chobi {

class GlassMenu;
class SeekSlider;

// The floating control bar. One row where there is room, two on a narrow window. Self-contained (signals in, setters out) so it can be hosted as an
// overlay today or in its own window if a native-window video surface is ever used.
class ControlsBar final : public GlassPanel {
  Q_OBJECT

 public:
  explicit ControlsBar(QWidget* parent = nullptr);

  int preferredHeight(int width) const;
  SeekSlider* seekSlider() const { return seekSlider_; }

  void setMenus(GlassMenu* audio, GlassMenu* subtitles, GlassMenu* speed);
  void setPaused(bool paused);
  void setPosition(double seconds);
  void setDuration(double seconds);
  void setVolume(double volume);
  void setMuted(bool muted);
  void setSpeed(double speed);
  void setFullscreen(bool fullscreen);
  void setMini(bool mini);  // one low row with only the most needed: see layoutMini()
  bool isInteracting() const;
  bool isSeeking() const;  // the seek bar is held

 signals:
  void playPauseClicked();
  void seekRequested(double seconds, bool exact);
  void volumeRequested(double volume);
  void muteClicked();
  void fullscreenClicked();
  void settingsClicked();

 protected:
  void resizeEvent(QResizeEvent* event) override;
  void changeEvent(QEvent* event) override;

 private:
  void retranslate();
  void layoutRow();
  void layoutTwoRows();
  void layoutMini();
  void updateFullscreenButton();
  void updateTimeLabels();
  QString remainingText(double position) const;

  QToolButton* playButton_;
  QLabel* positionLabel_;
  SeekSlider* seekSlider_;
  QLabel* remainingLabel_;  // "−1:19:38 / 1:32:12": time left, then the total
  QToolButton* muteButton_;
  QSlider* volumeSlider_;
  QToolButton* audioButton_;
  QToolButton* subtitleButton_;
  QToolButton* speedButton_;
  QToolButton* fullscreenButton_;
  QToolButton* settingsButton_;
  int positionWidth_ = 0;   // of the widest text this video needs
  int remainingWidth_ = 0;
  bool mini_ = false;
  bool fullscreen_ = false;
  QList<QWidget*> notInMini_;  // hidden while mini
  double position_ = 0;
  double duration_ = 0;
  long long shownSecond_ = -1;
};

}  // namespace chobi
