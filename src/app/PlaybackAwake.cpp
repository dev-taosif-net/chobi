// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/PlaybackAwake.h"

#include "app/WakeLock.h"
#include "engine/PlayerEngine.h"

namespace chobi {

PlaybackAwake::PlaybackAwake(PlayerEngine* engine, WakeLock* lock, QObject* parent)
    : QObject(parent), engine_(engine), lock_(lock) {
  // Everything awakeNeeded() depends on.
  connect(engine, &PlayerEngine::fileStarted, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::fileLoaded, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::fileEnded, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::pausedChanged, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::eofReachedChanged, this, &PlaybackAwake::update);
  connect(engine, &PlayerEngine::tracksChanged, this, &PlaybackAwake::update);
}

PlaybackAwake::~PlaybackAwake() { hold(core::Awake::No); }

void PlaybackAwake::update() { hold(core::awakeNeeded(engine_->state(), engine_->tracks())); }

void PlaybackAwake::hold(core::Awake what) {
  if (what == held_) return;
  held_ = what;
  lock_->hold(what);
}

}  // namespace chobi
