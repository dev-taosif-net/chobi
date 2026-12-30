// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "core/IPlayerEngine.h"
#include "core/KeyMap.h"
#include "core/VideoChoices.h"

namespace chobi::core {

// Window-management hooks the controller needs. Implemented by the main window and mocked in
// tests, so the Backspace ordering (pause -> leave fullscreen -> minimize) is verifiable headless.
class IWindowController {
 public:
  virtual ~IWindowController() = default;
  virtual bool isFullscreen() const = 0;
  virtual void setFullscreen(bool fullscreen) = 0;
  virtual void minimize() = 0;
  virtual void requestOpenFile() = 0;
  virtual void requestAdjacentFile(bool next) = 0;  // in the current video's folder
  virtual void requestQuit() = 0;
  virtual void showMessage(const std::string& text) = 0;
  // Shows the playback position on the OSD and keeps it current until the OSD hides, like
  // mpv's seek OSD. A keyframe seek lands past its target, so a fixed text would be wrong.
  virtual void showPosition() = 0;
  // The user picked an audio track in this language (a core::languageKey): keep it for later.
  virtual void rememberAudioLanguage(const std::string& language) = 0;
  // The same for the second subtitle; "": the user wants none.
  virtual void rememberSecondSubtitleLanguage(const std::string& language) = 0;
  virtual void takeScreenshot() = 0;  // finds a name for it, and reports how it went
  virtual void saveClip() = 0;        // the same, for the section that repeats
  virtual bool isSavingClip() const = 0;
  virtual void showClipProgress() = 0;
  // False where the desktop doesn't let a window decide that (Wayland).
  virtual bool canStayOnTop() const = 0;
  // Then whether the user can allow it in the settings.
  virtual bool canAllowStayOnTop() const = 0;
  virtual bool isAlwaysOnTop() const = 0;
  virtual void setAlwaysOnTop(bool onTop) = 0;
  virtual bool isMiniPlayer() const = 0;
  virtual void setMiniPlayer(bool mini) = 0;  // false: back to how the window was before
  virtual void showQueue() = 0;
  virtual void showShortcuts() = 0;
};

inline constexpr double kSeekStepSeconds = 5.0;
inline constexpr double kVolumeStep = 5.0;
inline constexpr double kChapterRestartSeconds = 3.0;  // back within these: the chapter before
inline constexpr double kMinLoopSeconds = 1.0;
inline constexpr double kNearEndSeconds = 0.5;  // this close to the video's end is the end
inline constexpr double kSubtitleDelayStep = 0.1;  // seconds
inline constexpr double kMaxSubtitleDelay = 60.0;  // both ways
inline constexpr double kAudioDelayStep = 0.05;    // the ear notices less than the eye reads
inline constexpr double kMaxAudioDelay = 10.0;
inline constexpr double kSubtitleScaleStep = 0.1;
inline constexpr double kMinSubtitleScale = 0.5;
inline constexpr double kMaxSubtitleScale = 2.0;
inline constexpr double kVolumeBoostStep = 3;  // dB
inline constexpr double kMaxVolumeBoost = 12;  // dB; also mpv's own limit
inline constexpr double kZoomStep = 0.1;
inline constexpr double kMaxZoom = 3.0;  // from 1
inline constexpr int kPictureLevelStep = 5;  // brightness and contrast
// How long after its end a subtitle line still is the one that R repeats.
inline constexpr double kLineMemorySeconds = 10;

// Clamps current + delta into [0, duration]. A duration <= 0 means "unknown" and only the
// lower bound applies.
double clampSeekTarget(double current, double delta, double duration);
double clampVolume(double volume);
double clampSubtitleDelay(double seconds);
double clampAudioDelay(double seconds);
double clampSubtitleScale(double scale);
double clampVolumeBoost(double decibels);
double clampZoom(double zoom);
int clampPictureLevel(double level);

// Turns user actions into engine commands. Holds no UI types.
class PlaybackController {
 public:
  PlaybackController(IPlayerEngine& engine, IWindowController& window);

  void trigger(Action action);

  void seekBy(double deltaSeconds);
  void seekTo(double seconds);
  void nextChapter();
  void previousChapter();  // or the start of the current one
  void goToChapter(std::size_t index);
  // Repeating a section: sets its start, then its end, then turns it off.
  void cycleLoop();
  void changeVolume(double delta);
  void togglePause();
  void play();  // at the end: from the start again
  void replay();  // from the start, without a message
  void pause();
  void stop();  // back to the start, paused
  void toggleMute();
  void toggleSubtitles();
  void chooseSecondSubtitle(std::int64_t id);  // the user's explicit choice; 0: none
  // Shown by itself in files that have subtitles in it. See rememberSecondSubtitleLanguage().
  void setSecondSubtitleLanguage(const std::string& language);
  void changeSubtitleDelay(double deltaSeconds);
  void resetSubtitleDelay();
  void changeSubtitleScale(double delta);
  void resetSubtitleScale();
  void chooseSubtitle(std::int64_t id);      // the user's explicit choice; 0: none
  void setSubtitleColor(std::size_t index);  // into kSubtitleColors
  void setSubtitleBackground(std::size_t index);
  void changeSubtitleLift(int delta);
  void resetSubtitleLift();
  void seekSubtitleLine(bool forward);
  // The line just heard, over and over until this is called again. Going to another line meanwhile
  // repeats that one.
  void toggleLineRepeat();
  void setSpeed(double speed);
  // The first press only pauses: the picture meant is the one on show then.
  void stepFrame(bool forward);
  void changeAudioDelay(double deltaSeconds);
  void resetAudioDelay();
  void changeVolumeBoost(double delta);
  void resetVolumeBoost();
  void toggleNightMode();
  void cycleAudioTrack();
  void chooseAudioTrack(std::int64_t id);  // the user's explicit choice, from a key or a menu
  void pauseAndMinimize();
  void toggleFullscreen();  // from the mini player: back to the window as it was
  void toggleFillScreen();
  void setAspectRatio(double ratio);  // one of kAspectRatios
  void changeZoom(double delta);
  void resetZoom();
  void rotate(bool clockwise);  // by a quarter
  void resetRotation();
  void changeBrightness(int delta);
  void resetBrightness();
  void changeContrast(int delta);
  void resetContrast();
  void toggleDeinterlace();
  void takeScreenshot();
  // The section set with cycleLoop(), as a video of its own. While one is being saved: how far it is.
  void saveClip();
  void toggleAlwaysOnTop();
  void toggleMiniPlayer();

  // What was set for the video that opens next, the last time it was open. Comes back once its
  // tracks are known.
  void setNextChoices(VideoChoices choices);
  VideoChoices choices() const;  // for the open video, to be kept

  // Engine notifications.
  void onSeekFinished();
  void onFileChanged();
  void onTracksChanged();
  void onSubtitleLineChanged();
  void onSubtitleLineMissing(bool forward);

 private:
  double playhead() const;  // where playback is, or is about to be
  void jumpTo(double seconds);  // exact, without a message
  void expectSeek(double target);
  bool hasSubtitles();  // tells the user when there are none
  bool hasVideo();      // the same
  void setSubtitleDelay(double seconds);
  void setAudioDelay(double seconds);
  void setSubtitleScale(double scale);
  void setVolumeBoost(double decibels);
  void setZoom(double zoom);
  void setRotation(int degrees);
  void setBrightness(int level);
  void setContrast(int level);
  void setSubtitleLift(int percent);
  bool hasSelectedSubtitle();  // tells the user when there is none
  bool lineRepeats() const;
  bool repeatCurrentLine();  // false: there is none
  void followLine();
  void restoreChoices();

  IPlayerEngine& engine_;
  IWindowController& window_;
  std::optional<double> pendingSeek_;  // target of an in-flight seek, so repeated keys add up
  std::int64_t lastSubtitleId_ = 0;
  std::string secondLanguage_;
  bool secondDecided_ = false;  // for this file: by the user, or from secondLanguage_
  bool lineLoop_ = false;       // the loop is a subtitle line, not a section
  int follow_ = 0;              // the direction in which the user left the line that repeats
  VideoChoices nextChoices_;
  VideoChoices choices_;  // of these only the tracks are kept up to date
  bool restored_ = false;
  std::string wantedSubtitle_;  // from choices_; its file may still be on its way
  bool subtitlesOff_ = false;   // by the user, for all videos
};

}  // namespace chobi::core
