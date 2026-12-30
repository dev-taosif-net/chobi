// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/Chapter.h"
#include "core/SubtitleLook.h"
#include "core/Track.h"

namespace chobi::core {

struct PlaybackState {
  bool loaded = false;  // a file is open and its streams are known
  bool tracksKnown = false;  // tracks() is about that file, no longer about the one before
  bool paused = false;
  bool muted = false;
  bool eofReached = false;
  bool subtitlesVisible = true;
  bool buffering = false;
  bool seekable = true;  // anywhere, not only in the part of a stream that is still in memory
  double position = 0;  // seconds
  double duration = 0;  // seconds, 0 when unknown (live streams, broken files)
  double volume = 100;  // 0..100
  double speed = 1;
  double subtitleDelay = 0;  // seconds; positive shows subtitles later
  double subtitleScale = 1;  // 1 is the normal size
  SubtitleLook subtitleLook;
  // The subtitle line on show, or else the last one that was, in playback time; negative: none yet.
  double lineStart = -1;
  double lineEnd = -1;
  double audioDelay = 0;     // seconds; positive plays the sound later
  double loopStart = -1;     // section played over and over, seconds; negative: not set
  double loopEnd = -1;       // it only repeats once both are set
  bool fillScreen = false;   // cut the picture's edges off instead of showing black bars
  double aspectRatio = 0;    // width / height forced on the picture; 0: as the file says
  double zoom = 1;           // 1 is the normal size
  int rotation = 0;          // degrees, clockwise, on top of what the file says
  int brightness = 0;        // -100..100
  int contrast = 0;          // the same
  bool deinterlace = false;  // for old television recordings
  double volumeBoost = 0;    // dB on top of the volume
  bool nightMode = false;    // quiet dialogue louder, loud scenes quieter
  std::string audioDevice;   // an AudioDevice::id
  std::string mediaTitle;
  std::string hwdec;  // active hardware decoder, "" for software decoding
};

// An external subtitle file to attach to a specific open() call.
struct SubtitleFile {
  std::string path;
  std::string title;
  std::string language;  // normalized tag, may be empty
  bool select = false;
};

// Commands the UI and controller may issue. Implementations must never block the caller:
// with libmpv's render API the UI thread is also the render thread and may only use the
// asynchronous client API.
class IPlayerEngine {
 public:
  virtual ~IPlayerEngine() = default;

  // Subtitles are bound to this particular load, so rapid file switching can never attach
  // one video's subtitles to another. Playback starts even if the previous video was paused,
  // and what belonged to the previous video goes back to normal: the subtitle delay, the loop, and
  // everything about the picture but fill screen.
  virtual void open(const std::string& pathOrUrl, double startSeconds,
                    std::vector<SubtitleFile> subtitles) = 0;
  virtual void stop() = 0;
  virtual void setPaused(bool paused) = 0;
  // exact=false seeks to the nearest keyframe (fast, used while dragging the seek bar).
  virtual void seekAbsolute(double seconds, bool exact) = 0;
  // Stock mpv's arrow-key seek: lands on a keyframe in the seek direction, so it is instant
  // but may overshoot the target. Repeated calls before mpv catches up add up.
  virtual void seekRelative(double deltaSeconds) = 0;
  virtual void setVolume(double volume) = 0;
  virtual void setMuted(bool muted) = 0;
  virtual void setSpeed(double speed) = 0;
  // Shows the next or the previous picture and stays paused there.
  virtual void stepFrame(bool forward) = 0;
  virtual void selectAudioTrack(std::int64_t id) = 0;
  // Files opened from now on start with an audio track in this language (a core::languageKey)
  // if they have one, never with a commentary because of it. "": each file's own default.
  virtual void setAudioLanguage(const std::string& language) = 0;
  virtual void selectSubtitleTrack(std::int64_t id) = 0;  // 0 disables subtitles, both of them
  // Another one, shown at the top of the picture. Text only. 0: none. Only for this file.
  virtual void selectSecondSubtitle(std::int64_t id) = 0;
  virtual void setSubtitlesVisible(bool visible) = 0;
  virtual void setSubtitleDelay(double seconds) = 0;
  virtual void setAudioDelay(double seconds) = 0;   // kept across files
  virtual void setSubtitleScale(double scale) = 0;  // kept across files
  virtual void setSubtitleLook(const SubtitleLook& look) = 0;  // kept across files
  // To the start of the next (1) or the previous (-1) line of the selected subtitles. Between two
  // lines the previous one is the one just gone. Stays where it is if there is none.
  virtual void seekSubtitleLine(int step) = 0;
  virtual void addSubtitleFile(const std::string& path, bool select, const std::string& title,
                               const std::string& language) = 0;

  // Both negative: off. With only `start`, playback goes on normally until there is an end too.
  virtual void setLoop(double start, double end) = 0;
  virtual void setFillScreen(bool fill) = 0;      // kept across files
  virtual void setAspectRatio(double ratio) = 0;  // 0: as the file says
  virtual void setZoom(double zoom) = 0;
  virtual void setRotation(int degrees) = 0;
  virtual void setBrightness(int level) = 0;
  virtual void setContrast(int level) = 0;
  virtual void setDeinterlace(bool on) = 0;
  // Kept across files. If it can't be used, the sound goes on where the system sends it.
  virtual void setAudioDevice(const std::string& id) = 0;
  virtual void setVolumeBoost(double decibels) = 0;  // kept across files
  virtual void setNightMode(bool on) = 0;            // kept across files
  // Saves the picture on show, with its subtitles if they are visible, in the video's own size.
  // The extension of `path` decides the format. Reports back when the file is written.
  virtual void takeScreenshot(const std::string& path) = 0;
  // Writes a part of the open file to `path` as an MP4 file, with the audio track and, if they are
  // visible, the subtitles selected now. Goes on in the background, also when another file opens.
  // One at a time: until it has reported back, further calls fail.
  virtual void saveClip(const std::string& path, double start, double end) = 0;
  virtual void cancelClip() = 0;  // reports back too

  virtual const PlaybackState& state() const = 0;
  virtual const std::vector<Track>& tracks() const = 0;
  virtual const std::vector<Chapter>& chapters() const = 0;  // by time; empty: the file has none
};

}  // namespace chobi::core
