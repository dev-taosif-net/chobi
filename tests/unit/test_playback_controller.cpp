// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include <cmath>

#include "core/PlaybackController.h"
#include "core/PlaybackSpeed.h"

using namespace chobi::core;

namespace {

struct RecordingEngine : IPlayerEngine {
  PlaybackState s;
  std::vector<Track> t;
  std::vector<Chapter> c;
  std::vector<std::string> log;

  void open(const std::string& p, double, std::vector<SubtitleFile>) override {
    log.push_back("open " + p);
  }
  void stop() override { log.push_back("stop"); }
  void setPaused(bool p) override {
    s.paused = p;
    log.push_back(p ? "pause" : "play");
  }
  void seekAbsolute(double sec, bool exact) override {
    log.push_back("seek " + std::to_string(sec) + (exact ? " exact" : " key"));
  }
  void seekRelative(double delta) override {
    log.push_back("seek " + std::to_string(delta) + " relative");
  }
  void setVolume(double v) override { s.volume = v; }
  void setMuted(bool m) override { s.muted = m; }
  void setSpeed(double v) override { s.speed = v; }
  void stepFrame(bool forward) override { log.push_back(forward ? "frame +1" : "frame -1"); }
  void setAudioDelay(double v) override { s.audioDelay = v; }
  void selectAudioTrack(std::int64_t id) override {
    for (Track& x : t) {
      if (x.type == TrackType::Audio) x.selected = x.id == id;
    }
  }
  void setAudioLanguage(const std::string& l) override { log.push_back("alang " + l); }
  void selectSubtitleTrack(std::int64_t id) override {
    for (Track& x : t) {
      if (x.type == TrackType::Subtitle) x.selected = x.id == id;
    }
  }
  void selectSecondSubtitle(std::int64_t id) override {
    for (Track& x : t) {
      if (x.type == TrackType::Subtitle) x.secondary = x.id == id;
    }
    log.push_back("second " + std::to_string(id));
  }
  void setSubtitlesVisible(bool v) override { s.subtitlesVisible = v; }
  void setSubtitleDelay(double v) override { s.subtitleDelay = v; }
  void setSubtitleScale(double v) override { s.subtitleScale = v; }
  void addSubtitleFile(const std::string&, bool, const std::string&, const std::string&) override {}
  void setLoop(double start, double end) override {
    s.loopStart = start;
    s.loopEnd = end;
  }
  void setFillScreen(bool v) override { s.fillScreen = v; }
  void setAspectRatio(double v) override { s.aspectRatio = v; }
  void setZoom(double v) override { s.zoom = v; }
  void setVolumeBoost(double v) override { s.volumeBoost = v; }
  void setNightMode(bool v) override { s.nightMode = v; }
  void takeScreenshot(const std::string& p) override { log.push_back("screenshot " + p); }
  void saveClip(const std::string& p, double, double) override { log.push_back("clip " + p); }
  void cancelClip() override {}
  const PlaybackState& state() const override { return s; }
  const std::vector<Track>& tracks() const override { return t; }
  const std::vector<Chapter>& chapters() const override { return c; }
};

struct RecordingWindow : IWindowController {
  bool fullscreen = false;
  std::vector<std::string> log;
  bool isFullscreen() const override { return fullscreen; }
  void setFullscreen(bool f) override {
    fullscreen = f;
    log.push_back(f ? "fullscreen" : "windowed");
  }
  void minimize() override { log.push_back("minimize"); }
  void requestOpenFile() override { log.push_back("open-dialog"); }
  void requestAdjacentFile(bool next) override { log.push_back(next ? "next" : "previous"); }
  void requestQuit() override { log.push_back("quit"); }
  void showMessage(const std::string& m) override { log.push_back("msg " + m); }
  void showPosition() override { log.push_back("position"); }
  void rememberAudioLanguage(const std::string& l) override { log.push_back("remember " + l); }
  void rememberSecondSubtitleLanguage(const std::string& l) override {
    log.push_back("remember second " + l);
  }
  void takeScreenshot() override { log.push_back("screenshot"); }
  bool saving = false;
  void saveClip() override { log.push_back("clip"); }
  bool isSavingClip() const override { return saving; }
  void showClipProgress() override { log.push_back("clip progress"); }
  bool wayland = false, xwayland = false, onTop = false, mini = false;
  bool canStayOnTop() const override { return !wayland; }
  bool canAllowStayOnTop() const override { return wayland && xwayland; }
  bool isAlwaysOnTop() const override { return onTop; }
  void setAlwaysOnTop(bool v) override { onTop = v; }
  bool isMiniPlayer() const override { return mini; }
  void setMiniPlayer(bool v) override {
    mini = v;
    log.push_back(v ? "mini" : "not mini");
  }
};

Track audio(std::int64_t id, bool selected, std::string lang = {}) {
  Track t;
  t.id = id;
  t.type = TrackType::Audio;
  t.selected = selected;
  t.language = std::move(lang);
  return t;
}

Track subtitle(std::int64_t id, bool selected, std::string lang = {}) {
  Track t;
  t.language = std::move(lang);
  t.id = id;
  t.type = TrackType::Subtitle;
  t.selected = selected;
  return t;
}

Track video(bool cover = false) {
  Track t;
  t.id = 1;
  t.selected = true;
  t.albumArt = cover;
  return t;
}

}  // namespace

class PlaybackControllerTest : public QObject {
  Q_OBJECT

  RecordingEngine engine;
  RecordingWindow window;

 private slots:
  void init() {
    engine = {};
    window = {};
    engine.s.loaded = engine.s.tracksKnown = true;
    engine.s.duration = 100;
    engine.s.position = 50;
  }

  void clampHelpers() {
    QCOMPARE(clampSeekTarget(50, 5, 100), 55.0);
    QCOMPARE(clampSeekTarget(2, -5, 100), 0.0);
    QCOMPARE(clampSeekTarget(98, 5, 100), 100.0);
    QCOMPARE(clampSeekTarget(98, 5, 0), 103.0);  // unknown duration: only lower bound
    QCOMPARE(clampVolume(103), 100.0);
    QCOMPARE(clampVolume(-2), 0.0);
    QCOMPARE(clampSubtitleDelay(-75), -60.0);
    QCOMPARE(clampSubtitleDelay(75), 60.0);
    QCOMPARE(clampSubtitleScale(0.1), 0.5);
    QCOMPARE(clampSubtitleScale(9), 2.0);
    QCOMPARE(clampSubtitleScale(std::nan("")), 1.0);
  }

  void seekFiveSecondsBothWays() {
    PlaybackController c(engine, window);
    c.trigger(Action::SeekForward);
    QCOMPARE(engine.log.back(), std::string("seek 5.000000 relative"));
    QCOMPARE(window.log.back(), std::string("position"));
    c.onSeekFinished();
    engine.s.position = 55;
    c.trigger(Action::SeekBackward);
    QCOMPARE(engine.log.back(), std::string("seek -5.000000 relative"));
  }

  void framesOneByOne() {
    PlaybackController c(engine, window);
    c.trigger(Action::NextFrame);
    QCOMPARE(window.log.back(), std::string("msg No video"));
    engine.t = {video()};
    c.trigger(Action::NextFrame);  // stops at the picture on show
    QCOMPARE(engine.log, std::vector<std::string>{"pause"});
    c.trigger(Action::NextFrame);
    QCOMPARE(engine.log.back(), std::string("frame +1"));
    QCOMPARE(window.log.back(), std::string("position"));
    c.trigger(Action::PreviousFrame);
    QCOMPARE(engine.log.back(), std::string("frame -1"));

    const std::size_t commands = engine.log.size();
    engine.s.eofReached = true;
    c.trigger(Action::NextFrame);
    QCOMPARE(engine.log.size(), commands);
    c.trigger(Action::PreviousFrame);
    QCOMPARE(engine.log.size(), commands + 1);
    engine.s.seekable = false;
    c.trigger(Action::PreviousFrame);
    QCOMPARE(engine.log.size(), commands + 1);
    QCOMPARE(window.log.back(), std::string("msg This stream can't go back"));
  }

  void audioDelay() {
    PlaybackController c(engine, window);
    c.trigger(Action::AudioLater);
    QCOMPARE(window.log.back(), std::string("msg No audio track"));
    engine.t = {audio(1, true)};
    for (int i = 0; i < 3; ++i) c.trigger(Action::AudioLater);
    QCOMPARE(engine.s.audioDelay, 0.15);
    QCOMPARE(window.log.back(), std::string("msg Audio 0.15 s later"));
    for (int i = 0; i < 4; ++i) c.trigger(Action::AudioEarlier);
    QCOMPARE(window.log.back(), std::string("msg Audio 0.05 s earlier"));
    c.trigger(Action::AudioLater);
    QCOMPARE(engine.s.audioDelay, 0.0);
    QCOMPARE(window.log.back(), std::string("msg Audio: normal timing"));
    c.changeAudioDelay(99);
    QCOMPARE(window.log.back(), std::string("msg Audio 10.00 s later"));
    c.resetAudioDelay();
    QCOMPARE(engine.s.audioDelay, 0.0);
  }

  void secondSubtitle() {
    PlaybackController c(engine, window);
    engine.t = {subtitle(1, true, "en"), subtitle(2, false, "ben"), subtitle(3, false)};
    engine.s.subtitlesVisible = false;
    c.chooseSecondSubtitle(2);
    QVERIFY(engine.t[1].secondary && engine.s.subtitlesVisible);
    QCOMPARE(window.log,
             std::vector<std::string>({"remember second bn", "msg Second subtitle: Bangla"}));
    c.chooseSecondSubtitle(3);  // one without a language says nothing about other files
    QCOMPARE(window.log.size(), std::size_t{3});

    // The next file.
    c.onFileChanged();
    engine.log.clear();
    engine.t = {subtitle(1, false, "en"), subtitle(2, false, "bn")};
    c.onTracksChanged();
    QVERIFY(engine.log.empty());  // none are shown
    engine.t[0].selected = true;
    c.onTracksChanged();
    c.onTracksChanged();
    QCOMPARE(engine.log, std::vector<std::string>{"second 2"});

    // Off, which the engine takes for both; and on again.
    engine.t[0].selected = engine.t[1].secondary = false;
    c.onTracksChanged();
    engine.t[0].selected = true;
    c.onTracksChanged();
    QCOMPARE(engine.log.size(), std::size_t{2});

    c.chooseSecondSubtitle(0);
    QCOMPARE(window.log.back(), std::string("msg Second subtitle off"));
    c.onTracksChanged();
    QVERIFY(!engine.t[1].secondary);
    c.onFileChanged();
    c.onTracksChanged();
    QVERIFY(!engine.t[1].secondary);
  }

  void pictureKeysNeedAVideo() {
    PlaybackController c(engine, window);
    engine.t = {audio(1, true), video(true)};  // music with a cover
    c.trigger(Action::ToggleFillScreen);
    c.trigger(Action::TakeScreenshot);
    c.setAspectRatio(4.0 / 3);
    c.changeZoom(kZoomStep);
    QCOMPARE(window.log, std::vector<std::string>(4, "msg No video"));
    engine.t = {video()};
    engine.s.loaded = false;
    c.trigger(Action::ToggleFillScreen);
    QCOMPARE(window.log.size(), std::size_t{5});
    QVERIFY(!engine.s.fillScreen && engine.s.aspectRatio == 0 && engine.s.zoom == 1);
  }

  void pictureActions() {
    PlaybackController c(engine, window);
    engine.t = {video()};
    c.trigger(Action::ToggleFillScreen);
    QVERIFY(engine.s.fillScreen);
    c.trigger(Action::ToggleFillScreen);
    QVERIFY(!engine.s.fillScreen);
    c.setAspectRatio(4.0 / 3);
    QCOMPARE(engine.s.aspectRatio, 4.0 / 3);
    c.setAspectRatio(0);
    QCOMPARE(engine.s.aspectRatio, 0.0);
    c.changeZoom(-kZoomStep);
    QCOMPARE(engine.s.zoom, 1.0);
    for (int i = 0; i < 25; ++i) c.changeZoom(kZoomStep);
    QCOMPARE(engine.s.zoom, 3.0);
    c.resetZoom();
    QCOMPARE(engine.s.zoom, 1.0);
    c.trigger(Action::TakeScreenshot);
    QCOMPARE(window.log.front(), std::string("msg Fill screen on"));
    QCOMPARE(window.log[1], std::string("msg Fill screen off"));
    QCOMPARE(window.log[2], std::string("msg Aspect ratio 4:3"));
    QCOMPARE(window.log[3], std::string("msg Aspect ratio as in the file"));
    QCOMPARE(window.log[5], std::string("msg Zoom 110%"));
    QCOMPARE(window.log.back(), std::string("screenshot"));
    QCOMPARE(clampZoom(std::nan("")), 1.0);
  }

  void alwaysOnTopSaysWhereItCannot() {
    PlaybackController c(engine, window);
    c.trigger(Action::ToggleAlwaysOnTop);
    QVERIFY(window.onTop);
    c.trigger(Action::ToggleAlwaysOnTop);
    QVERIFY(!window.onTop);
    window.wayland = true;
    c.trigger(Action::ToggleAlwaysOnTop);
    QVERIFY(!window.onTop);
    QVERIFY(window.log.back().find("Wayland") != std::string::npos);
    window.xwayland = true;
    c.trigger(Action::ToggleAlwaysOnTop);
    QVERIFY(!window.onTop);
    QVERIFY(window.log.back().find("settings") != std::string::npos);
  }

  void fullscreenKeyLeavesTheMiniPlayer() {
    PlaybackController c(engine, window);
    c.trigger(Action::ToggleMiniPlayer);
    c.trigger(Action::ToggleFullscreen);
    c.trigger(Action::ToggleFullscreen);
    c.trigger(Action::ToggleMiniPlayer);
    c.trigger(Action::ToggleMiniPlayer);
    QCOMPARE(window.log, (std::vector<std::string>{"mini", "not mini", "fullscreen", "mini",
                                                   "not mini"}));
  }

  void nextAndPreviousFileGoToTheWindow() {
    PlaybackController c(engine, window);
    c.trigger(Action::NextFile);
    c.trigger(Action::PreviousFile);
    QCOMPARE(window.log, (std::vector<std::string>{"next", "previous"}));
    QVERIFY(engine.log.empty());  // the current video keeps playing until the other one is found
  }

  void arrowKeysNeverSendAnExactSeek() {
    // An exact seek decodes from the previous keyframe up to its target: 110-350 ms per press
    // on a movie with 10 s keyframe gaps, where stock mpv's relative seek takes about 25 ms.
    PlaybackController c(engine, window);
    for (Action a : {Action::SeekForward, Action::SeekBackward, Action::SeekBackward}) {
      c.trigger(a);
      c.onSeekFinished();
    }
    QCOMPARE(engine.log.size(), std::size_t{3});
    for (const std::string& line : engine.log) {
      QVERIFY2(line.find(" relative") != std::string::npos, line.c_str());
    }
  }

  void repeatedSeeksAccumulateBeforeEngineCatchesUp() {
    PlaybackController c(engine, window);
    engine.s.position = 88;
    c.trigger(Action::SeekForward);
    c.trigger(Action::SeekForward);
    c.trigger(Action::SeekForward);  // 88 + 5 + 5 is past the end: only the 2 s that are left
    c.trigger(Action::SeekForward);  // already heading for the end: no command
    QCOMPARE(engine.log, (std::vector<std::string>{"seek 5.000000 relative",
                                                   "seek 5.000000 relative",
                                                   "seek 2.000000 relative"}));
  }

  void seekRespectsBoundaries() {
    PlaybackController c(engine, window);
    engine.s.position = 98;
    c.trigger(Action::SeekForward);
    QCOMPARE(engine.log.back(), std::string("seek 2.000000 relative"));
    c.onSeekFinished();
    engine.s.position = 100;
    const auto before = engine.log.size();
    c.trigger(Action::SeekForward);  // already at the end: no command
    QCOMPARE(engine.log.size(), before);
    engine.s.position = 3;
    c.trigger(Action::SeekBackward);
    QCOMPARE(engine.log.back(), std::string("seek -3.000000 relative"));
  }

  void seekBarStaysExact() {
    PlaybackController c(engine, window);
    c.seekTo(42);
    QCOMPARE(engine.log.back(), std::string("seek 42.000000 exact"));
    QCOMPARE(window.log.back(), std::string("position"));
  }

  void seekIgnoredWithoutFile() {
    PlaybackController c(engine, window);
    engine.s.loaded = false;
    c.trigger(Action::SeekForward);
    QVERIFY(engine.log.empty());
  }

  void chapterKeysJumpAndSayWhere() {
    PlaybackController c(engine, window);
    c.trigger(Action::NextChapter);
    c.trigger(Action::PreviousChapter);
    QCOMPARE(window.log, (std::vector<std::string>{"msg No chapters", "msg No chapters"}));
    QVERIFY(engine.log.empty());

    engine.c = {{0, "Intro"}, {30, ""}, {60, "End"}};
    engine.s.position = 10;
    c.trigger(Action::NextChapter);
    QCOMPARE(engine.log.back(), std::string("seek 30.000000 exact"));
    QCOMPARE(window.log.back(), std::string("msg Chapter 2"));
    c.trigger(Action::NextChapter);  // before the first seek is done
    QCOMPARE(engine.log.back(), std::string("seek 60.000000 exact"));
    QCOMPARE(window.log.back(), std::string("msg End"));
    const auto seeks = engine.log.size();
    c.trigger(Action::NextChapter);
    QCOMPARE(window.log.back(), std::string("msg This is the last chapter"));
    QCOMPARE(engine.log.size(), seeks);
    c.trigger(Action::PreviousChapter);
    c.trigger(Action::PreviousChapter);
    QCOMPARE(engine.log.back(), std::string("seek 0.000000 exact"));
    QCOMPARE(window.log.back(), std::string("msg Intro"));
  }

  void previousChapterFirstGoesToTheStartOfThisOne() {
    PlaybackController c(engine, window);
    engine.c = {{10, "One"}, {40, "Two"}};
    engine.s.position = 43;
    c.trigger(Action::PreviousChapter);
    QCOMPARE(engine.log.back(), std::string("seek 40.000000 exact"));
    c.onSeekFinished();
    engine.s.position = 42.9;
    c.trigger(Action::PreviousChapter);
    QCOMPARE(engine.log.back(), std::string("seek 10.000000 exact"));
    c.trigger(Action::PreviousChapter);  // nothing before the first one but the start of the video
    QCOMPARE(engine.log.back(), std::string("seek 0.000000 exact"));
    QCOMPARE(window.log.back(), std::string("position"));
    c.trigger(Action::PreviousChapter);
    QCOMPARE(engine.log.back(), std::string("seek 0.000000 exact"));
  }

  void aChapterAtTheVeryEndIsNoneToGoTo() {
    PlaybackController c(engine, window);
    engine.c = {{0, "Film"}, {99.9, ""}};
    c.trigger(Action::NextChapter);
    QCOMPARE(window.log.back(), std::string("msg This is the last chapter"));
    QVERIFY(engine.log.empty());
    c.goToChapter(2);  // e.g. from a menu about another file
    QVERIFY(engine.log.empty());
    engine.s.loaded = false;
    c.goToChapter(0);
    c.trigger(Action::PreviousChapter);
    QVERIFY(engine.log.empty());
  }

  void sectionStartEndOff() {
    PlaybackController c(engine, window);
    c.trigger(Action::LoopSection);
    QCOMPARE(engine.s.loopStart, 50.0);
    QVERIFY(engine.s.loopEnd < 0);
    QCOMPARE(window.log.back(), std::string("msg Repeat from 0:50. Press L again at the end"));
    engine.s.position = 72.5;
    c.trigger(Action::LoopSection);
    QCOMPARE(engine.s.loopStart, 50.0);
    QCOMPARE(engine.s.loopEnd, 72.5);
    QCOMPARE(engine.log, (std::vector<std::string>{"seek 50.000000 exact"}));
    QCOMPARE(window.log.back(), std::string(u8"msg Repeating 0:50 \u2013 1:12"));
    c.trigger(Action::LoopSection);
    QVERIFY(engine.s.loopStart < 0 && engine.s.loopEnd < 0);
    QCOMPARE(window.log.back(), std::string("msg Repeat off"));
  }

  void sectionSetBackwardsIsSwapped() {
    PlaybackController c(engine, window);
    c.trigger(Action::LoopSection);
    engine.s.position = 20;
    c.trigger(Action::LoopSection);
    QCOMPARE(engine.s.loopStart, 20.0);
    QCOMPARE(engine.s.loopEnd, 50.0);
    QCOMPARE(engine.log.back(), std::string("seek 20.000000 exact"));
  }

  void sectionTooShortIsRefused() {
    PlaybackController c(engine, window);
    c.trigger(Action::LoopSection);
    engine.s.position = 50.9;
    c.trigger(Action::LoopSection);
    QCOMPARE(window.log.back(), std::string("msg Too short to repeat: at least 1 second"));
    QCOMPARE(engine.s.loopStart, 50.0);  // the start stays: only the end was too early
    QVERIFY(engine.s.loopEnd < 0);
    QVERIFY(engine.log.empty());
    engine.s.position = 51;
    c.trigger(Action::LoopSection);
    QCOMPARE(engine.s.loopEnd, 51.0);
  }

  void sectionUpToTheEndTakesInAllOfIt() {
    PlaybackController c(engine, window);
    engine.s.position = 90;
    c.trigger(Action::LoopSection);
    engine.s.position = 97;  // the length in the file was a little too much
    engine.s.eofReached = engine.s.paused = true;
    c.trigger(Action::LoopSection);
    QCOMPARE(engine.s.loopEnd, 100.0);
    QCOMPARE(engine.log, (std::vector<std::string>{"seek 90.000000 exact", "play"}));

    engine.setLoop(90, -1);
    engine.log.clear();
    c.onSeekFinished();
    engine.s.eofReached = false;  // paused by the user, close to the end
    engine.s.paused = true;
    engine.s.position = 99.7;
    c.trigger(Action::LoopSection);
    QCOMPARE(engine.s.loopEnd, 100.0);
    QCOMPARE(engine.log, (std::vector<std::string>{"seek 90.000000 exact"}));
  }

  void sectionNeedsAVideoThatCanGoBack() {
    PlaybackController c(engine, window);
    engine.s.seekable = false;
    c.trigger(Action::LoopSection);
    QCOMPARE(window.log.back(), std::string("msg This stream can't repeat a section"));
    engine.s.seekable = true;
    engine.s.duration = 0;
    c.trigger(Action::LoopSection);
    QCOMPARE(window.log.back(), std::string("msg This stream can't repeat a section"));
    engine.s.duration = 100;
    engine.s.loaded = false;
    window.log.clear();
    c.trigger(Action::LoopSection);
    QVERIFY(window.log.empty());
    QVERIFY(engine.s.loopStart < 0);
  }

  void volumeStepsAndClamps() {
    PlaybackController c(engine, window);
    engine.s.volume = 50;
    c.trigger(Action::VolumeUp);
    QCOMPARE(engine.s.volume, 55.0);
    c.trigger(Action::VolumeDown);
    c.trigger(Action::VolumeDown);
    QCOMPARE(engine.s.volume, 45.0);
    engine.s.volume = 98;
    c.trigger(Action::VolumeUp);
    QCOMPARE(engine.s.volume, 100.0);
    c.trigger(Action::VolumeUp);
    QCOMPARE(engine.s.volume, 100.0);
    engine.s.volume = 3;
    c.trigger(Action::VolumeDown);
    QCOMPARE(engine.s.volume, 0.0);
  }

  void backspacePausesThenLeavesFullscreenThenMinimizes() {
    PlaybackController c(engine, window);
    engine.s.paused = false;
    window.fullscreen = true;
    c.trigger(Action::PauseAndMinimize);
    QCOMPARE(engine.log.back(), std::string("pause"));
    QCOMPARE(window.log, (std::vector<std::string>{"windowed", "minimize"}));
    QVERIFY(engine.s.paused);
  }

  void backspaceWindowedJustMinimizes() {
    PlaybackController c(engine, window);
    c.trigger(Action::PauseAndMinimize);
    QCOMPARE(window.log, (std::vector<std::string>{"minimize"}));
  }

  void togglePauseAndReplayAtEnd() {
    PlaybackController c(engine, window);
    engine.s.paused = false;
    c.trigger(Action::TogglePause);
    QVERIFY(engine.s.paused);
    engine.s.eofReached = true;
    c.trigger(Action::TogglePause);
    QCOMPARE(engine.log[engine.log.size() - 2], std::string("seek 0.000000 exact"));
    QCOMPARE(engine.log.back(), std::string("play"));
  }

  void playPauseAndStop() {
    PlaybackController c(engine, window);
    c.trigger(Action::Play);  // already does
    QVERIFY(engine.log.empty());
    c.trigger(Action::Pause);
    c.trigger(Action::Pause);
    QCOMPARE(engine.log, std::vector<std::string>{"pause"});
    c.trigger(Action::Play);
    QCOMPARE(engine.log.back(), std::string("play"));

    engine.log.clear();
    c.trigger(Action::Stop);
    QCOMPARE(engine.log, (std::vector<std::string>{"pause", "seek 0.000000 exact"}));

    engine.log.clear();
    engine.s.eofReached = true;
    c.trigger(Action::Play);  // at the end: from the start again
    QCOMPARE(engine.log, (std::vector<std::string>{"seek 0.000000 exact", "play"}));

    engine.log.clear();
    engine.s = {};
    engine.s.paused = true;
    for (Action a : {Action::Play, Action::Pause, Action::Stop}) c.trigger(a);
    QVERIFY(engine.log.empty());  // nothing open
  }

  void streamsMayRefuseToGoBack() {
    PlaybackController c(engine, window);
    engine.s.seekable = false;
    engine.s.position = 50;
    c.trigger(Action::Stop);
    QCOMPARE(engine.log, std::vector<std::string>{"pause"});

    engine.log.clear();
    c.seekTo(0);  // refused: nothing more is heard of it
    c.seekBy(-5);
    c.seekBy(-5);
    QCOMPARE(engine.log, (std::vector<std::string>{"seek 0.000000 exact", "seek -5.000000 relative",
                                                   "seek -5.000000 relative"}));
  }

  void cycleAudioWraps() {
    PlaybackController c(engine, window);
    engine.t = {audio(1, true, "en"), audio(2, false, "bn"), audio(3, false)};
    c.trigger(Action::CycleAudioTrack);
    QVERIFY(engine.t[1].selected);
    QCOMPARE(window.log.back(), std::string("msg Audio: Bangla"));
    c.trigger(Action::CycleAudioTrack);
    QVERIFY(engine.t[2].selected);
    QCOMPARE(window.log.back(), std::string("msg Audio: Unknown language"));
    c.trigger(Action::CycleAudioTrack);
    QVERIFY(engine.t[0].selected);
  }

  void choosingAudioRemembersItsLanguage() {
    PlaybackController c(engine, window);
    engine.t = {audio(1, true, "eng"), audio(2, false, "hin"), audio(3, false, "und"),
                audio(4, false, "eng")};
    engine.t[3].title = "Director's Commentary";
    c.trigger(Action::CycleAudioTrack);
    QCOMPARE(engine.log, std::vector<std::string>{"alang hi"});
    QCOMPARE(window.log, (std::vector<std::string>{"remember hi", "msg Audio: Hindi"}));
    c.chooseAudioTrack(3);  // no language
    c.chooseAudioTrack(4);  // a commentary
    QVERIFY(engine.t[3].selected);
    QCOMPARE(engine.log.size(), std::size_t{1});
    QCOMPARE(window.log.size(), std::size_t{2});
  }

  void cycleAudioSingleOrNone() {
    PlaybackController c(engine, window);
    c.trigger(Action::CycleAudioTrack);
    QCOMPARE(window.log.back(), std::string("msg No audio track"));
    engine.t = {audio(1, true, "en")};
    c.trigger(Action::CycleAudioTrack);
    QCOMPARE(window.log.back(), std::string("msg Audio: English (only track)"));
  }

  void subtitleToggle() {
    PlaybackController c(engine, window);
    c.trigger(Action::ToggleSubtitles);
    QCOMPARE(window.log.back(), std::string("msg No subtitles"));

    Track sub;
    sub.id = 4;
    sub.type = TrackType::Subtitle;
    sub.language = "bn";
    sub.selected = true;
    engine.t = {sub};
    c.onTracksChanged();
    c.trigger(Action::ToggleSubtitles);
    QVERIFY(!engine.s.subtitlesVisible);
    c.trigger(Action::ToggleSubtitles);
    QVERIFY(engine.s.subtitlesVisible);

    engine.selectSubtitleTrack(0);  // turned off from the menu
    c.trigger(Action::ToggleSubtitles);
    QVERIFY(engine.t[0].selected);  // S brings the last one back
    QVERIFY(engine.s.subtitlesVisible);
  }

  void subtitleDelayStepsAndClamps() {
    PlaybackController c(engine, window);
    engine.t = {subtitle(1, true)};
    c.trigger(Action::SubtitlesLater);
    QCOMPARE(engine.s.subtitleDelay, 0.1);
    QCOMPARE(window.log.back(), std::string("msg Subtitles 0.1 s later"));
    for (int i = 0; i < 2; ++i) c.trigger(Action::SubtitlesLater);
    QVERIFY(engine.s.subtitleDelay == 0.3);  // exactly: 0.1 three times adds up to more
    QCOMPARE(window.log.back(), std::string("msg Subtitles 0.3 s later"));
    for (int i = 0; i < 3; ++i) c.trigger(Action::SubtitlesEarlier);
    QVERIFY(engine.s.subtitleDelay == 0);
    QCOMPARE(window.log.back(), std::string("msg Subtitles: normal timing"));
    for (int i = 0; i < 12; ++i) c.trigger(Action::SubtitlesEarlier);
    QCOMPARE(window.log.back(), std::string("msg Subtitles 1.2 s earlier"));
    c.resetSubtitleDelay();
    QVERIFY(engine.s.subtitleDelay == 0);

    engine.s.subtitleDelay = 59.95;
    c.trigger(Action::SubtitlesLater);
    c.trigger(Action::SubtitlesLater);
    QCOMPARE(engine.s.subtitleDelay, 60.0);
    engine.s.subtitleDelay = -60;
    c.trigger(Action::SubtitlesEarlier);
    QCOMPARE(engine.s.subtitleDelay, -60.0);
    QCOMPARE(window.log.back(), std::string("msg Subtitles 60.0 s earlier"));
  }

  void subtitleSizeStepsAndClamps() {
    PlaybackController c(engine, window);
    engine.t = {subtitle(1, true)};
    c.trigger(Action::SubtitlesBigger);
    c.trigger(Action::SubtitlesBigger);
    QCOMPARE(window.log.back(), std::string("msg Subtitle size 120%"));
    for (int i = 0; i < 2; ++i) c.trigger(Action::SubtitlesSmaller);
    QVERIFY(engine.s.subtitleScale == 1);
    for (int i = 0; i < 30; ++i) c.trigger(Action::SubtitlesBigger);
    QCOMPARE(engine.s.subtitleScale, 2.0);
    for (int i = 0; i < 30; ++i) c.trigger(Action::SubtitlesSmaller);
    QCOMPARE(engine.s.subtitleScale, 0.5);
    QCOMPARE(window.log.back(), std::string("msg Subtitle size 50%"));
    c.resetSubtitleScale();
    QVERIFY(engine.s.subtitleScale == 1);
    QCOMPARE(window.log.back(), std::string("msg Subtitle size 100%"));
  }

  void subtitleAdjustmentsNeedASubtitleTrack() {
    PlaybackController c(engine, window);
    engine.t = {audio(1, true)};
    for (Action a : {Action::SubtitlesEarlier, Action::SubtitlesLater, Action::SubtitlesBigger,
                     Action::SubtitlesSmaller}) {
      window.log.clear();
      c.trigger(a);
      QCOMPARE(window.log, (std::vector<std::string>{"msg No subtitles"}));
    }
    QCOMPARE(engine.s.subtitleDelay, 0.0);
    QCOMPARE(engine.s.subtitleScale, 1.0);
  }

  void speedKeysGoThroughTheMenu() {
    PlaybackController c(engine, window);
    c.trigger(Action::Faster);
    QCOMPARE(window.log.back(), std::string("msg Speed 1.25×"));
    for (int i = 0; i < 9; ++i) c.trigger(Action::Faster);
    QCOMPARE(engine.s.speed, 2.0);
    QCOMPARE(window.log.back(), std::string("msg Speed 2×"));
    c.trigger(Action::NormalSpeed);
    QCOMPARE(engine.s.speed, 1.0);
    c.trigger(Action::Slower);
    c.trigger(Action::Slower);
    c.trigger(Action::Slower);
    QCOMPARE(engine.s.speed, 0.5);
    QCOMPARE(window.log.back(), std::string("msg Speed 0.5×"));
  }

  void speedInBetweenGoesToTheNearestStep() {
    QCOMPARE(fasterSpeed(1.1), 1.25);
    QCOMPARE(slowerSpeed(1.1), 1.0);
    QCOMPARE(fasterSpeed(1.7500001), 2.0);  // float noise is no step
    QCOMPARE(slowerSpeed(1.7499999), 1.5);
    QCOMPARE(fasterSpeed(0.1), 0.5);
    QCOMPARE(slowerSpeed(0.1), 0.5);
    QCOMPARE(slowerSpeed(5), 2.0);
    QCOMPARE(fasterSpeed(5), 2.0);
  }

  void volumeBoostStepsAndClamps() {
    PlaybackController c(engine, window);
    c.changeVolumeBoost(kVolumeBoostStep);
    QCOMPARE(window.log.back(), std::string("msg Volume boost +3 dB"));
    for (int i = 0; i < 9; ++i) c.changeVolumeBoost(kVolumeBoostStep);
    QCOMPARE(engine.s.volumeBoost, 12.0);
    c.changeVolumeBoost(-kVolumeBoostStep);
    QCOMPARE(engine.s.volumeBoost, 9.0);
    c.resetVolumeBoost();
    c.changeVolumeBoost(-kVolumeBoostStep);
    QCOMPARE(engine.s.volumeBoost, 0.0);
    QCOMPARE(window.log.back(), std::string("msg Volume boost off"));
    QCOMPARE(clampVolumeBoost(std::nan("")), 0.0);
    c.trigger(Action::VolumeUp);  // the volume itself still ends at 100
    QCOMPARE(engine.s.volume, 100.0);
  }

  void nightModeKey() {
    PlaybackController c(engine, window);
    c.trigger(Action::ToggleNightMode);
    QVERIFY(engine.s.nightMode);
    QCOMPARE(window.log.back(), std::string("msg Night mode on"));
    c.trigger(Action::ToggleNightMode);
    QVERIFY(!engine.s.nightMode);
    QCOMPARE(window.log.back(), std::string("msg Night mode off"));
  }

  void fullscreenMuteOpenQuit() {
    PlaybackController c(engine, window);
    c.trigger(Action::ToggleFullscreen);
    QVERIFY(window.fullscreen);
    c.trigger(Action::ToggleMute);
    QVERIFY(engine.s.muted);
    c.trigger(Action::OpenFile);
    QCOMPARE(window.log.back(), std::string("open-dialog"));
    c.trigger(Action::Quit);
    QCOMPARE(window.log.back(), std::string("quit"));
  }

  void clipNeedsASection() {
    PlaybackController c(engine, window);
    c.trigger(Action::SaveClip);
    QCOMPARE(window.log.back(), std::string("msg No video"));
    engine.t = {video()};
    c.trigger(Action::SaveClip);
    QCOMPARE(window.log.back(),
             std::string("msg Press L where the clip starts and L where it ends, then V"));
    engine.setLoop(10, -1);
    c.trigger(Action::SaveClip);
    QCOMPARE(window.log.back(), std::string("msg Press L where the clip ends, then V"));
    engine.setLoop(10, 70);
    c.trigger(Action::SaveClip);
    QCOMPARE(window.log.back(), std::string("clip"));
    window.saving = true;
    engine.s.loaded = false;  // it goes on whatever happens to the video
    c.trigger(Action::SaveClip);
    QCOMPARE(window.log.back(), std::string("clip progress"));
  }
};

QTEST_APPLESS_MAIN(PlaybackControllerTest)
#include "test_playback_controller.moc"
