// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

#include "core/Awake.h"

namespace chobi {

class PlayerEngine;
class WakeLock;

// Holds the wake lock exactly while something plays; lets go when destroyed.
class PlaybackAwake final : public QObject {
  Q_OBJECT

 public:
  // Both must outlive this object.
  PlaybackAwake(PlayerEngine* engine, WakeLock* lock, QObject* parent);
  ~PlaybackAwake() override;

 private:
  void update();
  void hold(core::Awake what);

  PlayerEngine* engine_;
  WakeLock* lock_;
  core::Awake held_ = core::Awake::No;
};

}  // namespace chobi
