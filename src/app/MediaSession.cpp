// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/MediaSession.h"

#include "app/MediaControls.h"
#include "engine/PlayerEngine.h"

namespace chobi {

using Status = core::NowPlaying::Status;

MediaSession::MediaSession(PlayerEngine* engine, MediaControls* controls, QObject* parent)
    : QObject(parent), engine_(engine), controls_(controls) {
  clock_.start();
  updateTimer_.setSingleShot(true);
  updateTimer_.setInterval(0);
  connect(&updateTimer_, &QTimer::timeout, this, &MediaSession::update);
  const auto later = [this] { updateTimer_.start(); };
  // Everything nowPlaying() depends on.
  connect(engine, &PlayerEngine::fileStarted, this, later);
  connect(engine, &PlayerEngine::fileLoaded, this, later);
  connect(engine, &PlayerEngine::fileEnded, this, later);
  connect(engine, &PlayerEngine::pausedChanged, this, later);
  connect(engine, &PlayerEngine::eofReachedChanged, this, later);
  connect(engine, &PlayerEngine::durationChanged, this, later);
  connect(engine, &PlayerEngine::speedChanged, this, later);
  connect(engine, &PlayerEngine::volumeChanged, this, later);
  connect(engine, &PlayerEngine::positionChanged, this, &MediaSession::onPosition);
}

MediaSession::~MediaSession() { controls_->show({}); }

void MediaSession::setVideo(const core::OpenVideo& video) {
  video_ = video;
  updateTimer_.start();
}

void MediaSession::update() {
  const core::NowPlaying now = core::nowPlaying(engine_->state(), video_);
  if (now == shown_) return;
  const bool moves =
      now.status != shown_.status || now.id != shown_.id || now.speed != shown_.speed;
  shown_ = now;
  controls_->show(now);
  // The desktop starts counting anew here.
  if (moves) {
    const bool open = now.status != Status::Stopped && !video_.opening;
    tellPosition(open ? engine_->state().position : 0, false);
  }
}

void MediaSession::onPosition(double seconds) {
  if (video_.opening || !engine_->state().loaded) return;  // still the video before
  if (told_.isWrong(seconds, clock_.elapsed() / 1000.0)) {
    tellPosition(seconds, true);
  } else {
    controls_->setPosition(seconds, false);
  }
}

void MediaSession::tellPosition(double seconds, bool jumped) {
  told_.tell(seconds, shown_.status == Status::Playing ? shown_.speed : 0,
             clock_.elapsed() / 1000.0);
  controls_->setPosition(seconds, jumped);
}

}  // namespace chobi
