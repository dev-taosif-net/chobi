// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/PlaybackAwake.h"

#include "app/WakeLock.h"
#include "engine/PlayerEngine.h"

namespace chobi {

PlaybackAwake::PlaybackAwake(PlayerEngine* engine, WakeLock* lock, int releaseDelayMs,
                             QObject* parent)
    : QObject(parent), engine_(engine), lock_(lock) {
  releaseTimer_.setSingleShot(true);
  releaseTimer_.setInterval(releaseDelayMs);
  connect(&releaseTimer_, &QTimer::timeout, this, [this] { hold(core::Awake::No); });
  // Everything awakeNeeded() depends on.
  connect(engine, &PlayerEngine::fileStarted, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::fileLoaded, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::fileEnded, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::pausedChanged, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::eofReachedChanged, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::tracksChanged, this, &PlaybackAwake::update);
}

PlaybackAwake::~PlaybackAwake() { hold(core::Awake::No); }

void PlaybackAwake::update() {
  const core::Awake needed = core::awakeNeeded(engine_->state(), engine_->tracks());
  if (needed != core::Awake::No) {
    releaseTimer_.stop();
    hold(needed);
  } else if (held_ != core::Awake::No && !releaseTimer_.isActive()) {
    releaseTimer_.start();
  }
}

void PlaybackAwake::hold(core::Awake what) {
  if (what == held_) return;
  held_ = what;
  lock_->hold(what);
}

}  // namespace chobi
