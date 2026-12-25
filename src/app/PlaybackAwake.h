// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QTimer>

#include "core/Awake.h"

namespace chobi {

class PlayerEngine;
class WakeLock;

// Holds the wake lock while something plays; lets go when destroyed, and `releaseDelayMs` after
// playback stops: nobody may have touched the computer for a whole episode, so letting go at its
// end could turn the screen off before the next one starts.
class PlaybackAwake final : public QObject {
  Q_OBJECT

 public:
  // Both must outlive this object.
  PlaybackAwake(PlayerEngine* engine, WakeLock* lock, int releaseDelayMs, QObject* parent);
  ~PlaybackAwake() override;

 private:
  void update();
  void hold(core::Awake what);

  PlayerEngine* engine_;
  WakeLock* lock_;
  core::Awake held_ = core::Awake::No;
  QTimer releaseTimer_;
};

}  // namespace chobi
