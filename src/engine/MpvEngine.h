// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <map>
#include <memory>
#include <optional>

#include <QByteArray>
#include <QPointer>
#include <QStringList>
#include <QTimer>

#include "engine/PlayerEngine.h"

struct mpv_handle;
struct mpv_event;
struct mpv_event_property;
struct mpv_node;

namespace chobi {

class ClipWriter;
class Thumbnailer;

// libmpv-backed engine. All state reaches the UI through observed properties and events
// (no polling). After construction only the asynchronous, render-thread-safe parts of the
// client API are used, because the GUI thread also drives mpv_render_context_render().
class MpvEngine final : public PlayerEngine {
  Q_OBJECT

 public:
  struct Options {
    bool headless = false;           // vo=null/ao=null, for tests and benchmarks
    QString fontsDir;                // bundled subtitle fonts, optional
    QString subtitleFont;            // family for plain-text subtitles; empty: mpv's default
    QStringList preferredLanguages;  // ISO 639-1, best first; drives subtitle selection
    bool verboseLog = false;         // forward mpv log lines to stderr
    double initialVolume = 100;      // 0..100, e.g. the remembered volume
    double initialSubtitleScale = 1;  // the remembered subtitle size
    core::SubtitleLook initialSubtitleLook;
    std::string initialAudioDevice;   // the remembered one; "": the system's
    QByteArray nightModeFilter;       // tests: instead of the real one, e.g. one that is missing
  };

  explicit MpvEngine(const Options& options, QObject* parent = nullptr);
  ~MpvEngine() override;

  bool isValid() const { return mpv_ != nullptr; }
  QString initError() const { return initError_; }
  mpv_handle* handle() const { return mpv_; }

  // core::IPlayerEngine
  void open(const std::string& pathOrUrl, double startSeconds,
            std::vector<core::SubtitleFile> subtitles) override;
  void stop() override;
  void setPaused(bool paused) override;
  void seekAbsolute(double seconds, bool exact) override;
  void seekRelative(double deltaSeconds) override;
  void setVolume(double volume) override;
  void setMuted(bool muted) override;
  void setSpeed(double speed) override;
  void stepFrame(bool forward) override;
  void selectAudioTrack(std::int64_t id) override;
  void setAudioLanguage(const std::string& language) override;
  void selectSubtitleTrack(std::int64_t id) override;
  void selectSecondSubtitle(std::int64_t id) override;
  void setSubtitlesVisible(bool visible) override;
  void setSubtitleDelay(double seconds) override;
  void setAudioDelay(double seconds) override;
  void setSubtitleScale(double scale) override;
  void setSubtitleLook(const core::SubtitleLook& look) override;
  void seekSubtitleLine(int step) override;
  void addSubtitleFile(const std::string& path, bool select, const std::string& title,
                       const std::string& language) override;
  void setLoop(double start, double end) override;
  void setFillScreen(bool fill) override;
  void setAspectRatio(double ratio) override;
  void setZoom(double zoom) override;
  void setRotation(int degrees) override;
  void setBrightness(int level) override;
  void setContrast(int level) override;
  void setDeinterlace(bool on) override;
  void setAudioDevice(const std::string& id) override;
  void requestAudioDevices() override;
  void setVolumeBoost(double decibels) override;
  void setNightMode(bool on) override;
  void takeScreenshot(const std::string& path) override;
  void saveClip(const std::string& path, double start, double end) override;
  void cancelClip() override;
  void setSubtitleFloor(int percent) override;
  void setSubtitleCeiling(int percent) override;
  void requestThumbnail(double seconds, const QSize& box) override;
  double videoAspect() const override { return picture_.aspect; }
  const core::PlaybackState& state() const override { return state_; }
  const std::vector<core::Track>& tracks() const override { return tracks_; }
  const std::vector<core::Chapter>& chapters() const override { return chapters_; }

  // The picture inside the window, from mpv's osd-dimensions.
  struct Picture {
    double aspect = 0;       // of all of it, also what is cut off; 0: unknown
    double windowShare = 1;  // the window's height / the picture's
    double cutBottom = 0;    // how much of its height is cut off below
  };

 private:
  void processEvents();
  void handleEvent(const mpv_event& event);
  void handleProperty(std::uint64_t id, const mpv_event_property& property);
  void command(std::initializer_list<const char*> args, std::uint64_t replyId = 0);
  void setFlag(const char* name, bool value);
  void setDouble(const char* name, double value);
  void setString(const char* name, const char* value);
  void onLoadReply(std::uint64_t serial, int error, const mpv_node& result);
  void attachSubtitles(std::int64_t entryId);
  void placePicture();
  void placeSubtitles();
  void askForTracks();
  void forgetTracks();
  void setTracks(const mpv_event_property& trackList);
  void avoidCommentary();
  void stopThumbnails();
  void applyNightMode();
  void nightModeFailed();
  void applySubtitle(std::int64_t id);
  void showSubtitleLine();
  void startLineSeek();
  void askForLine();
  void onLineSeekTimeout();
  void endLineSeek();
  void forgetSubtitleLine();
  void audioDeviceFailed();
  void startClip(const QByteArray& source);
  void setChapters(std::vector<core::Chapter> chapters);

  mpv_handle* mpv_ = nullptr;
  QString initError_;
  bool verboseLog_ = false;
  std::atomic<bool> wakeupPending_{false};
  Picture picture_;
  bool coverShown_ = false;  // an album cover instead of a video
  QByteArray fileAspect_;  // mpv's word for "as the file says"
  core::PlaybackState state_;
  std::vector<core::Track> tracks_;
  std::vector<core::Chapter> chapters_;
  bool seekable_ = false;           // mpv says so also when only
  bool partiallySeekable_ = false;  // the cached part of a stream is
  std::uint64_t screenshotSerial_ = 0;
  std::map<std::uint64_t, QString> pendingScreenshots_;  // being written, by serial
  QByteArray fontsDir_, subtitleFont_;  // see Options
  struct ClipOrder {
    QString target;
    double start, end;
    std::int64_t entry;  // the file it is a part of
    // As it was seen and heard at that moment.
    core::PlaybackState state;
    std::vector<core::Track> tracks;
  };
  std::optional<ClipOrder> clipOrder_;  // waiting for the path of its file
  std::unique_ptr<ClipWriter> clip_;    // being saved
  std::string openedSource_;            // of the last open()
  QPointer<Thumbnailer> thumbnailer_;   // of that file, while somebody looks for a place in it
  bool thumbnailsFailed_ = false;
  bool stepping_ = false;  // mpv plays a moment for the next frame: that isn't playback
  QString lastLogError_;
  // Subtitles waiting for their file: keyed by open() serial until mpv tells us the playlist
  // entry id, then by entry id until that entry's file-loaded event.
  std::uint64_t openSerial_ = 0;
  std::map<std::uint64_t, std::vector<core::SubtitleFile>> pendingBySerial_;
  std::map<std::int64_t, std::vector<core::SubtitleFile>> pendingByEntry_;
  std::int64_t currentEntry_ = -1;
  // Picked since the file opened (0: off), while subtitle files may still be loading.
  std::optional<std::int64_t> pickedSubtitle_;
  bool audioDeviceGone_ = false;  // but mpv is still starting playback; see handleProperty()
  int subtitleFloor_ = 100;
  int subtitleCeiling_ = 0;
  double lineStart_ = -1, lineEnd_ = -1;  // what mpv last said; -1: no line on show
  // Going to another line. mpv doesn't tell when it knows none, it just stays where it is.
  enum class LineSeek { Idle, Asked, Moving, Reading } lineSeek_ = LineSeek::Idle;
  int lineSteps_ = 0;         // of the one under way
  int lineStepsWaiting_ = 0;  // pressed meanwhile; mpv would lose some of them
  int lineTries_ = 0;
  bool readsAhead_ = false;
  QTimer lineTimer_;
  std::vector<core::AudioDevice> audioDevices_;  // until mpv says which system is in use
  QByteArray nightModeFilter_;
  QByteArray subtitlePosition_ = "100.00";  // what mpv has for sub-pos
  std::string audioLanguage_;   // remembered language, see core/AudioChoice.h
  bool dropAudioPick_ = false;  // the picked track must not carry over to the next file
  bool switchingFile_ = false;  // between open() and the new file's start
  std::int64_t openedEntry_ = -1;  // of the last open(); -1 until mpv has told
};

}  // namespace chobi
