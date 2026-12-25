// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include "core/NowPlaying.h"

namespace chobi {

class MediaControls;
class PlayerEngine;

// Keeps the desktop's media controls up to date with the engine. Tells them about changes only;
// they work out the position in between. Clears them when destroyed.
class MediaSession final : public QObject {
  Q_OBJECT

 public:
  // Both must outlive this object.
  MediaSession(PlayerEngine* engine, MediaControls* controls, QObject* parent);
  ~MediaSession() override;

  void setVideo(const core::OpenVideo& video);

 private:
  void update();
  void onPosition(double seconds);
  void tellPosition(double seconds, bool jumped);

  PlayerEngine* engine_;
  MediaControls* controls_;
  core::OpenVideo video_;
  core::NowPlaying shown_;
  core::RemotePosition told_;
  QElapsedTimer clock_;
  QTimer updateTimer_;  // several signals of one moment make one update
};

}  // namespace chobi
