// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/PlaybackController.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/AudioChoice.h"
#include "core/PlaybackSpeed.h"
#include "core/TrackLabel.h"

namespace chobi::core {
namespace {

constexpr double kEpsilon = 1e-3;

std::vector<const Track*> tracksOfType(const std::vector<Track>& tracks, TrackType type) {
  std::vector<const Track*> out;
  for (const Track& t : tracks) {
    if (t.type == type) out.push_back(&t);
  }
  return out;
}

// To the nearest tenth, so that steps of 0.1 come back to exactly 0 or 1.
double roundToTenth(double v) { return std::round(v * 10) / 10; }

}  // namespace

double clampSeekTarget(double current, double delta, double duration) {
  double target = current + delta;
  if (!std::isfinite(target) || target < 0) target = 0;
  if (duration > 0 && target > duration) target = duration;
  return target;
}

double clampVolume(double volume) {
  if (!std::isfinite(volume)) return 0;
  return std::clamp(volume, 0.0, 100.0);
}

double clampSubtitleDelay(double seconds) {
  if (!std::isfinite(seconds)) return 0;
  return std::clamp(seconds, -kMaxSubtitleDelay, kMaxSubtitleDelay);
}

double clampSubtitleScale(double scale) {
  if (!std::isfinite(scale)) return 1;
  return std::clamp(scale, kMinSubtitleScale, kMaxSubtitleScale);
}

double clampVolumeBoost(double decibels) {
  if (!std::isfinite(decibels)) return 0;
  return std::clamp(decibels, 0.0, kMaxVolumeBoost);
}

PlaybackController::PlaybackController(IPlayerEngine& engine, IWindowController& window)
    : engine_(engine), window_(window) {}

void PlaybackController::trigger(Action action) {
  switch (action) {
    case Action::SeekForward: seekBy(kSeekStepSeconds); break;
    case Action::SeekBackward: seekBy(-kSeekStepSeconds); break;
    case Action::VolumeUp: changeVolume(kVolumeStep); break;
    case Action::VolumeDown: changeVolume(-kVolumeStep); break;
    case Action::TogglePause: togglePause(); break;
    case Action::PauseAndMinimize: pauseAndMinimize(); break;
    case Action::ToggleFullscreen: toggleFullscreen(); break;
    case Action::ToggleMute: toggleMute(); break;
    case Action::ToggleSubtitles: toggleSubtitles(); break;
    case Action::SubtitlesEarlier: changeSubtitleDelay(-kSubtitleDelayStep); break;
    case Action::SubtitlesLater: changeSubtitleDelay(kSubtitleDelayStep); break;
    case Action::SubtitlesBigger: changeSubtitleScale(kSubtitleScaleStep); break;
    case Action::SubtitlesSmaller: changeSubtitleScale(-kSubtitleScaleStep); break;
    case Action::CycleAudioTrack: cycleAudioTrack(); break;
    case Action::OpenFile: window_.requestOpenFile(); break;
    case Action::NextFile: window_.requestAdjacentFile(true); break;
    case Action::PreviousFile: window_.requestAdjacentFile(false); break;
    case Action::Quit: window_.requestQuit(); break;
    // chapters and loop
    case Action::NextChapter: break;
    case Action::PreviousChapter: break;
    case Action::LoopSection: break;
    // speed and sound
    case Action::Slower: setSpeed(slowerSpeed(engine_.state().speed)); break;
    case Action::Faster: setSpeed(fasterSpeed(engine_.state().speed)); break;
    case Action::NormalSpeed: setSpeed(1); break;
    case Action::ToggleNightMode: toggleNightMode(); break;
    // picture and window
    case Action::ToggleFillScreen: break;
    case Action::TakeScreenshot: break;
    case Action::ToggleAlwaysOnTop: break;
    case Action::ToggleMiniPlayer: break;
    case Action::None: break;
  }
}

void PlaybackController::seekBy(double delta) {
  const PlaybackState& s = engine_.state();
  if (!s.loaded) return;
  const double base = pendingSeek_.value_or(s.position);
  const double target = clampSeekTarget(base, delta, s.duration);
  if (std::fabs(target - base) < kEpsilon) return;  // already at a boundary
  // Never an exact seek here: those decode from the previous keyframe up to the target, which
  // made every press lag on real movies. This is what stock mpv's arrow keys do.
  engine_.seekRelative(target - base);
  pendingSeek_ = target;
  window_.showPosition();
}

void PlaybackController::seekTo(double seconds) {
  const PlaybackState& s = engine_.state();
  if (!s.loaded) return;
  const double target = clampSeekTarget(seconds, 0, s.duration);
  engine_.seekAbsolute(target, true);
  pendingSeek_ = target;
  window_.showPosition();
}

void PlaybackController::changeVolume(double delta) {
  const double v = clampVolume(engine_.state().volume + delta);
  engine_.setVolume(v);
  window_.showMessage("Volume " + std::to_string(static_cast<int>(std::lround(v))) + "%" +
                      (engine_.state().muted ? " (muted)" : ""));
}

void PlaybackController::togglePause() {
  const PlaybackState& s = engine_.state();
  if (!s.loaded) return;
  if (s.paused && s.eofReached) {  // replay from the start after the end
    seekTo(0);
    engine_.setPaused(false);
    return;
  }
  engine_.setPaused(!s.paused);
}

void PlaybackController::toggleMute() {
  const bool muted = !engine_.state().muted;
  engine_.setMuted(muted);
  window_.showMessage(muted ? "Muted" : "Unmuted");
}

void PlaybackController::toggleSubtitles() {
  const auto subs = tracksOfType(engine_.tracks(), TrackType::Subtitle);
  if (!hasSubtitles()) return;
  const auto selected = std::find_if(subs.begin(), subs.end(),
                                     [](const Track* t) { return t->selected; });
  if (selected != subs.end()) {
    const bool visible = !engine_.state().subtitlesVisible;
    engine_.setSubtitlesVisible(visible);
    window_.showMessage(visible ? "Subtitles: " + trackLabel(**selected) : "Subtitles off");
    return;
  }
  // Nothing selected (turned off from the menu): bring back the last one, else the first.
  const Track* pick = subs.front();
  for (const Track* t : subs) {
    if (t->id == lastSubtitleId_) pick = t;
  }
  engine_.selectSubtitleTrack(pick->id);
  engine_.setSubtitlesVisible(true);
  window_.showMessage("Subtitles: " + trackLabel(*pick));
}

bool PlaybackController::hasSubtitles() {
  if (!tracksOfType(engine_.tracks(), TrackType::Subtitle).empty()) return true;
  window_.showMessage("No subtitles");
  return false;
}

void PlaybackController::changeSubtitleDelay(double delta) {
  setSubtitleDelay(engine_.state().subtitleDelay + delta);
}

void PlaybackController::resetSubtitleDelay() { setSubtitleDelay(0); }

void PlaybackController::setSubtitleDelay(double seconds) {
  if (!hasSubtitles()) return;
  const double delay = clampSubtitleDelay(roundToTenth(seconds));
  engine_.setSubtitleDelay(delay);
  const long tenths = std::lround(std::fabs(delay) * 10);
  if (tenths == 0) {
    window_.showMessage("Subtitles: normal timing");
    return;
  }
  window_.showMessage("Subtitles " + std::to_string(tenths / 10) + "." +
                      std::to_string(tenths % 10) + (delay < 0 ? " s earlier" : " s later"));
}

void PlaybackController::changeSubtitleScale(double delta) {
  setSubtitleScale(engine_.state().subtitleScale + delta);
}

void PlaybackController::resetSubtitleScale() { setSubtitleScale(1); }

void PlaybackController::setSubtitleScale(double value) {
  if (!hasSubtitles()) return;
  const double scale = clampSubtitleScale(roundToTenth(value));
  engine_.setSubtitleScale(scale);
  window_.showMessage("Subtitle size " + std::to_string(std::lround(scale * 100)) + "%");
}

void PlaybackController::setSpeed(double speed) {
  engine_.setSpeed(speed);
  window_.showMessage("Speed " + speedText(speed));
}

void PlaybackController::changeVolumeBoost(double delta) {
  setVolumeBoost(engine_.state().volumeBoost + delta);
}

void PlaybackController::resetVolumeBoost() { setVolumeBoost(0); }

void PlaybackController::setVolumeBoost(double decibels) {
  const double boost = clampVolumeBoost(decibels);
  engine_.setVolumeBoost(boost);
  window_.showMessage(boost > 0 ? "Volume boost +" + std::to_string(std::lround(boost)) + " dB"
                                : "Volume boost off");
}

void PlaybackController::toggleNightMode() {
  const bool on = !engine_.state().nightMode;
  // First the message: the engine may answer that this can't be done.
  window_.showMessage(on ? "Night mode on" : "Night mode off");
  engine_.setNightMode(on);
}

void PlaybackController::cycleAudioTrack() {
  const auto audio = tracksOfType(engine_.tracks(), TrackType::Audio);
  if (audio.empty()) {
    window_.showMessage("No audio track");
    return;
  }
  if (audio.size() == 1) {
    window_.showMessage("Audio: " + trackLabel(*audio.front()) + " (only track)");
    return;
  }
  std::size_t current = audio.size() - 1;  // nothing selected -> start at the first track
  for (std::size_t i = 0; i < audio.size(); ++i) {
    if (audio[i]->selected) current = i;
  }
  const Track* next = audio[(current + 1) % audio.size()];
  const std::string label = trackLabel(*next);
  chooseAudioTrack(next->id);
  window_.showMessage("Audio: " + label);
}

void PlaybackController::chooseAudioTrack(std::int64_t id) {
  for (const Track* t : tracksOfType(engine_.tracks(), TrackType::Audio)) {
    if (t->id != id) continue;
    // Before selecting: the engine decides with it whether the pick may carry over.
    if (const std::string language = languageToRemember(*t); !language.empty()) {
      engine_.setAudioLanguage(language);
      window_.rememberAudioLanguage(language);
    }
    engine_.selectAudioTrack(id);
    return;
  }
}

void PlaybackController::pauseAndMinimize() {
  if (engine_.state().loaded) engine_.setPaused(true);
  if (window_.isFullscreen()) window_.setFullscreen(false);
  window_.minimize();
}

void PlaybackController::toggleFullscreen() { window_.setFullscreen(!window_.isFullscreen()); }

void PlaybackController::onSeekFinished() { pendingSeek_.reset(); }

void PlaybackController::onFileChanged() {
  pendingSeek_.reset();
  lastSubtitleId_ = 0;
}

void PlaybackController::onTracksChanged() {
  for (const Track& t : engine_.tracks()) {
    if (t.type == TrackType::Subtitle && t.selected) lastSubtitleId_ = t.id;
  }
}

}  // namespace chobi::core
