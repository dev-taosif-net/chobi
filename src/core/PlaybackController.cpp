// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/PlaybackController.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/AudioChoice.h"
#include "core/Chapter.h"
#include "core/Language.h"
#include "core/PictureFit.h"
#include "core/PlaybackSpeed.h"
#include "core/SubtitleChoice.h"
#include "core/Text.h"
#include "core/TimeFormat.h"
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

std::string number(double v) { return std::to_string(std::lround(v)); }

// 0.05 with 2 decimals: "0.05".
std::string withDecimals(double v, int decimals) {
  const long unit = decimals == 1 ? 10 : 100;
  const long parts = std::lround(std::fabs(v) * static_cast<double>(unit));
  const std::string fraction = std::to_string(parts % unit);
  return std::to_string(parts / unit) + "." +
         std::string(static_cast<std::size_t>(decimals) - fraction.size(), '0') + fraction;
}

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

double clampAudioDelay(double seconds) {
  if (!std::isfinite(seconds)) return 0;
  return std::clamp(seconds, -kMaxAudioDelay, kMaxAudioDelay);
}

double clampSubtitleScale(double scale) {
  if (!std::isfinite(scale)) return 1;
  return std::clamp(scale, kMinSubtitleScale, kMaxSubtitleScale);
}

double clampVolumeBoost(double decibels) {
  if (!std::isfinite(decibels)) return 0;
  return std::clamp(decibels, 0.0, kMaxVolumeBoost);
}

double clampZoom(double zoom) {
  if (!std::isfinite(zoom)) return 1;
  return std::clamp(zoom, 1.0, kMaxZoom);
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
    case Action::AudioEarlier: changeAudioDelay(-kAudioDelayStep); break;
    case Action::AudioLater: changeAudioDelay(kAudioDelayStep); break;
    case Action::CycleAudioTrack: cycleAudioTrack(); break;
    case Action::OpenFile: window_.requestOpenFile(); break;
    case Action::NextFile: window_.requestAdjacentFile(true); break;
    case Action::PreviousFile: window_.requestAdjacentFile(false); break;
    case Action::Quit: window_.requestQuit(); break;
    // chapters and loop
    case Action::NextChapter: nextChapter(); break;
    case Action::PreviousChapter: previousChapter(); break;
    case Action::LoopSection: cycleLoop(); break;
    // speed and sound
    case Action::Slower: setSpeed(slowerSpeed(engine_.state().speed)); break;
    case Action::Faster: setSpeed(fasterSpeed(engine_.state().speed)); break;
    case Action::NormalSpeed: setSpeed(1); break;
    case Action::NextFrame: stepFrame(true); break;
    case Action::PreviousFrame: stepFrame(false); break;
    case Action::ToggleNightMode: toggleNightMode(); break;
    // picture and window
    case Action::ToggleFillScreen: toggleFillScreen(); break;
    case Action::TakeScreenshot: takeScreenshot(); break;
    case Action::SaveClip: saveClip(); break;
    case Action::ToggleAlwaysOnTop: toggleAlwaysOnTop(); break;
    case Action::ToggleMiniPlayer: toggleMiniPlayer(); break;
    // media keys and the desktop's media controls
    case Action::Play: play(); break;
    case Action::Pause: pause(); break;
    case Action::Stop: stop(); break;
    case Action::None: break;
  }
}

void PlaybackController::seekBy(double delta) {
  const PlaybackState& s = engine_.state();
  if (!s.loaded) return;
  const double base = playhead();
  const double target = clampSeekTarget(base, delta, s.duration);
  if (std::fabs(target - base) < kEpsilon) return;  // already at a boundary
  // Never an exact seek here: those decode from the previous keyframe up to the target, which
  // made every press lag on real movies. This is what stock mpv's arrow keys do.
  engine_.seekRelative(target - base);
  expectSeek(target);
  window_.showPosition();
}

void PlaybackController::seekTo(double seconds) {
  if (!engine_.state().loaded) return;
  jumpTo(seconds);
  window_.showPosition();
}

double PlaybackController::playhead() const {
  return pendingSeek_.value_or(engine_.state().position);
}

void PlaybackController::jumpTo(double seconds) {
  const double target = clampSeekTarget(seconds, 0, engine_.state().duration);
  engine_.seekAbsolute(target, true);
  expectSeek(target);
}

// In a stream the player may refuse to go there and never says so. Waiting for it would leave the
// seek keys counting from a place that was never reached.
void PlaybackController::expectSeek(double target) {
  if (engine_.state().seekable) pendingSeek_ = target;
}

void PlaybackController::nextChapter() {
  const PlaybackState& s = engine_.state();
  if (!s.loaded) return;
  const std::vector<Chapter>& chapters = engine_.chapters();
  if (chapters.empty()) {
    window_.showMessage(tr("No chapters"));
    return;
  }
  const std::optional<std::size_t> next = chapterAfter(chapters, playhead());
  // Some files mark their very end too: going there would only end the video.
  if (!next || (s.duration > 0 && chapters[*next].start >= s.duration - kNearEndSeconds)) {
    window_.showMessage(tr("This is the last chapter"));
    return;
  }
  goToChapter(*next);
}

void PlaybackController::previousChapter() {
  if (!engine_.state().loaded) return;
  const std::vector<Chapter>& chapters = engine_.chapters();
  if (chapters.empty()) {
    window_.showMessage(tr("No chapters"));
    return;
  }
  const std::optional<std::size_t> current = chapterAt(chapters, playhead());
  if (!current) {  // before the first one
    seekTo(0);
    return;
  }
  if (playhead() - chapters[*current].start >= kChapterRestartSeconds) {
    goToChapter(*current);
  } else if (const auto before = chapterBefore(chapters, *current)) {
    goToChapter(*before);
  } else if (chapters[*current].start < kChapterRestartSeconds) {
    goToChapter(*current);  // the first one, from its start again
  } else {
    seekTo(0);
  }
}

void PlaybackController::goToChapter(std::size_t index) {
  const std::vector<Chapter>& chapters = engine_.chapters();
  if (!engine_.state().loaded || index >= chapters.size()) return;
  jumpTo(chapters[index].start);
  window_.showMessage(chapterName(chapters, index));
}

void PlaybackController::cycleLoop() {
  const PlaybackState& s = engine_.state();
  if (!s.loaded) return;
  if (s.loopStart >= 0 && s.loopEnd >= 0) {
    engine_.setLoop(-1, -1);
    window_.showMessage(tr("Repeat off"));
    return;
  }
  // mpv would get stuck at the end of the section, trying to go back over and over.
  if (!s.seekable || s.duration <= 0) {
    window_.showMessage(tr("This stream can't repeat a section"));
    return;
  }
  const bool hours = s.duration >= 3600;
  const double here = clampSeekTarget(playhead(), 0, s.duration);
  if (s.loopStart < 0) {
    engine_.setLoop(here, -1);
    window_.showMessage(tr("Repeat from %1. Press L again at the end", {formatTime(here, hours)}));
    return;
  }
  const double start = std::min(here, s.loopStart);
  double end = std::max(here, s.loopStart);
  // The last frame starts a little before the end. A section up to there has to include the very
  // end, or seeking there would leave it and end the video.
  if ((s.eofReached && here >= s.loopStart) || end > s.duration - kNearEndSeconds) {
    end = s.duration;
  }
  if (end - start < kMinLoopSeconds) {
    window_.showMessage(tr("Too short to repeat: at least 1 second"));
    return;
  }
  const bool ended = s.eofReached && s.paused;
  engine_.setLoop(start, end);
  // Not only to show what was set: mpv repeats nothing while playback is already past the end,
  // and by now it is.
  jumpTo(start);
  if (ended) engine_.setPaused(false);  // paused by the end, not by the user
  window_.showMessage(tr("Repeating %1 – %2", {formatTime(start, hours), formatTime(end, hours)}));
}

void PlaybackController::changeVolume(double delta) {
  const double v = clampVolume(engine_.state().volume + delta);
  engine_.setVolume(v);
  window_.showMessage(engine_.state().muted ? tr("Volume %1% (muted)", {number(v)})
                                            : tr("Volume %1%", {number(v)}));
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

void PlaybackController::play() {
  if (engine_.state().paused) togglePause();
}

void PlaybackController::pause() {
  const PlaybackState& s = engine_.state();
  if (s.loaded && !s.paused) engine_.setPaused(true);
}

void PlaybackController::stop() {
  pause();
  if (engine_.state().seekable) seekTo(0);  // a live stream has no start to go back to
}

void PlaybackController::toggleMute() {
  const bool muted = !engine_.state().muted;
  engine_.setMuted(muted);
  window_.showMessage(muted ? tr("Muted") : tr("Unmuted"));
}

void PlaybackController::toggleSubtitles() {
  const auto subs = tracksOfType(engine_.tracks(), TrackType::Subtitle);
  if (!hasSubtitles()) return;
  const auto selected = std::find_if(subs.begin(), subs.end(),
                                     [](const Track* t) { return t->selected; });
  if (selected != subs.end()) {
    const bool visible = !engine_.state().subtitlesVisible;
    engine_.setSubtitlesVisible(visible);
    window_.showMessage(visible ? tr("Subtitles: %1", {trackLabel(**selected)})
                                : tr("Subtitles off"));
    return;
  }
  // Nothing selected (turned off from the menu): bring back the last one, else the first.
  const Track* pick = subs.front();
  for (const Track* t : subs) {
    if (t->id == lastSubtitleId_) pick = t;
  }
  const std::string label = trackLabel(*pick);
  engine_.selectSubtitleTrack(pick->id);
  engine_.setSubtitlesVisible(true);
  window_.showMessage(tr("Subtitles: %1", {label}));
}

void PlaybackController::chooseSecondSubtitle(std::int64_t id) {
  secondDecided_ = true;
  if (id <= 0) {
    secondLanguage_.clear();
    window_.rememberSecondSubtitleLanguage({});
    engine_.selectSecondSubtitle(0);
    window_.showMessage(tr("Second subtitle off"));
    return;
  }
  for (const Track* t : tracksOfType(engine_.tracks(), TrackType::Subtitle)) {
    if (t->id != id) continue;
    if (const std::string language = languageKey(t->language); !language.empty()) {
      secondLanguage_ = language;
      window_.rememberSecondSubtitleLanguage(language);
    }
    const std::string label = trackLabel(*t);
    engine_.selectSecondSubtitle(id);
    if (!engine_.state().subtitlesVisible) engine_.setSubtitlesVisible(true);
    window_.showMessage(tr("Second subtitle: %1", {label}));
    return;
  }
}

void PlaybackController::setSecondSubtitleLanguage(const std::string& language) {
  secondLanguage_ = language;
}

bool PlaybackController::hasSubtitles() {
  if (!tracksOfType(engine_.tracks(), TrackType::Subtitle).empty()) return true;
  window_.showMessage(tr("No subtitles"));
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
  const std::string amount = withDecimals(delay, 1);
  window_.showMessage(delay == 0  ? tr("Subtitles: normal timing")
                      : delay < 0 ? tr("Subtitles %1 s earlier", {amount})
                                  : tr("Subtitles %1 s later", {amount}));
}

void PlaybackController::changeSubtitleScale(double delta) {
  setSubtitleScale(engine_.state().subtitleScale + delta);
}

void PlaybackController::resetSubtitleScale() { setSubtitleScale(1); }

void PlaybackController::setSubtitleScale(double value) {
  if (!hasSubtitles()) return;
  const double scale = clampSubtitleScale(roundToTenth(value));
  engine_.setSubtitleScale(scale);
  window_.showMessage(tr("Subtitle size %1%", {number(scale * 100)}));
}

void PlaybackController::setSpeed(double speed) {
  engine_.setSpeed(speed);
  window_.showMessage(tr("Speed %1", {speedText(speed)}));
}

void PlaybackController::stepFrame(bool forward) {
  if (!hasVideo()) return;
  const PlaybackState& s = engine_.state();
  if (!s.paused) {
    engine_.setPaused(true);
    return;
  }
  if (forward && s.eofReached) return;  // no picture follows
  if (!forward && !s.seekable) {
    window_.showMessage(tr("This stream can't go back"));
    return;
  }
  engine_.stepFrame(forward);
  window_.showPosition();
}

void PlaybackController::changeAudioDelay(double delta) {
  setAudioDelay(engine_.state().audioDelay + delta);
}

void PlaybackController::resetAudioDelay() { setAudioDelay(0); }

void PlaybackController::setAudioDelay(double seconds) {
  if (tracksOfType(engine_.tracks(), TrackType::Audio).empty()) {
    window_.showMessage(tr("No audio track"));
    return;
  }
  // To whole steps, so that they come back to exactly 0.
  const double delay = clampAudioDelay(std::round(seconds * 20) / 20);
  engine_.setAudioDelay(delay);
  const std::string amount = withDecimals(delay, 2);
  window_.showMessage(delay == 0  ? tr("Audio: normal timing")
                      : delay < 0 ? tr("Audio %1 s earlier", {amount})
                                  : tr("Audio %1 s later", {amount}));
}

void PlaybackController::changeVolumeBoost(double delta) {
  setVolumeBoost(engine_.state().volumeBoost + delta);
}

void PlaybackController::resetVolumeBoost() { setVolumeBoost(0); }

void PlaybackController::setVolumeBoost(double decibels) {
  const double boost = clampVolumeBoost(decibels);
  engine_.setVolumeBoost(boost);
  window_.showMessage(boost > 0 ? tr("Volume boost +%1 dB", {number(boost)})
                                : tr("Volume boost off"));
}

void PlaybackController::toggleNightMode() {
  const bool on = !engine_.state().nightMode;
  // First the message: the engine may answer that this can't be done.
  window_.showMessage(on ? tr("Night mode on") : tr("Night mode off"));
  engine_.setNightMode(on);
}

void PlaybackController::cycleAudioTrack() {
  const auto audio = tracksOfType(engine_.tracks(), TrackType::Audio);
  if (audio.empty()) {
    window_.showMessage(tr("No audio track"));
    return;
  }
  if (audio.size() == 1) {
    window_.showMessage(tr("Audio: %1 (only track)", {trackLabel(*audio.front())}));
    return;
  }
  std::size_t current = audio.size() - 1;  // nothing selected -> start at the first track
  for (std::size_t i = 0; i < audio.size(); ++i) {
    if (audio[i]->selected) current = i;
  }
  const Track* next = audio[(current + 1) % audio.size()];
  const std::string label = trackLabel(*next);
  chooseAudioTrack(next->id);
  window_.showMessage(tr("Audio: %1", {label}));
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

void PlaybackController::toggleFullscreen() {
  if (window_.isMiniPlayer()) {
    window_.setMiniPlayer(false);
  } else {
    window_.setFullscreen(!window_.isFullscreen());
  }
}

bool PlaybackController::hasVideo() {
  if (engine_.state().loaded && showsVideo(engine_.tracks())) return true;
  window_.showMessage(tr("No video"));
  return false;
}

void PlaybackController::toggleFillScreen() {
  if (!hasVideo()) return;
  const bool fill = !engine_.state().fillScreen;
  engine_.setFillScreen(fill);
  window_.showMessage(fill ? tr("Fill screen on") : tr("Fill screen off"));
}

void PlaybackController::setAspectRatio(double ratio) {
  if (!hasVideo()) return;
  for (const AspectRatio& a : kAspectRatios) {
    if (a.value != ratio) continue;
    engine_.setAspectRatio(ratio);
    window_.showMessage(ratio > 0 ? tr("Aspect ratio %1", {a.name})
                                  : tr("Aspect ratio as in the file"));
  }
}

void PlaybackController::changeZoom(double delta) { setZoom(engine_.state().zoom + delta); }

void PlaybackController::resetZoom() { setZoom(1); }

void PlaybackController::setZoom(double value) {
  if (!hasVideo()) return;
  const double zoom = clampZoom(roundToTenth(value));
  engine_.setZoom(zoom);
  window_.showMessage(tr("Zoom %1%", {number(zoom * 100)}));
}

void PlaybackController::takeScreenshot() {
  if (hasVideo()) window_.takeScreenshot();
}

void PlaybackController::saveClip() {
  if (window_.isSavingClip()) {
    window_.showClipProgress();
    return;
  }
  if (!hasVideo()) return;
  const PlaybackState& s = engine_.state();
  if (s.loopStart < 0) {
    window_.showMessage(tr("Press L where the clip starts and L where it ends, then V"));
  } else if (s.loopEnd < 0) {
    window_.showMessage(tr("Press L where the clip ends, then V"));
  } else {
    window_.saveClip();
  }
}

void PlaybackController::toggleAlwaysOnTop() {
  if (!window_.canStayOnTop()) {
    window_.showMessage(window_.canAllowStayOnTop()
                            ? tr("Turn on “Allow always on top” in the settings first")
                            : tr("Wayland doesn't allow this, but the desktop's window menu may"));
    return;
  }
  const bool onTop = !window_.isAlwaysOnTop();
  window_.setAlwaysOnTop(onTop);
  window_.showMessage(onTop ? tr("Always on top") : tr("No longer on top"));
}

void PlaybackController::toggleMiniPlayer() { window_.setMiniPlayer(!window_.isMiniPlayer()); }

void PlaybackController::onSeekFinished() { pendingSeek_.reset(); }

void PlaybackController::onFileChanged() {
  pendingSeek_.reset();
  lastSubtitleId_ = 0;
  secondDecided_ = false;
}

void PlaybackController::onTracksChanged() {
  bool selected = false;
  for (const Track& t : engine_.tracks()) {
    if (t.type != TrackType::Subtitle || !t.selected) continue;
    lastSubtitleId_ = t.id;
    selected = true;
  }
  if (!selected) {
    secondDecided_ = false;  // turned off, which took the second one along: it returns with them
  } else if (!secondDecided_ && engine_.state().tracksKnown) {
    if (const std::int64_t id = secondSubtitle(engine_.tracks(), secondLanguage_)) {
      secondDecided_ = true;  // first: the engine reports the change right away
      engine_.selectSecondSubtitle(id);
    }
  }
}

}  // namespace chobi::core
