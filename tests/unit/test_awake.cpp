// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/Awake.h"

using namespace chobi::core;

namespace {

Track track(TrackType type, bool selected, bool albumArt = false) {
  Track t;
  t.id = 1;
  t.type = type;
  t.selected = selected;
  t.albumArt = albumArt;
  return t;
}

PlaybackState playing() {
  PlaybackState s;
  s.loaded = true;
  return s;
}

}  // namespace

class AwakeTest : public QObject {
  Q_OBJECT

  const std::vector<Track> film{track(TrackType::Video, true), track(TrackType::Audio, true)};

 private slots:
  void onlyWhilePlaying() {
    QVERIFY(awakeNeeded(playing(), film) == Awake::Display);

    QVERIFY(awakeNeeded(PlaybackState{}, film) == Awake::No);  // nothing loaded
    PlaybackState paused = playing();
    paused.paused = true;
    QVERIFY(awakeNeeded(paused, film) == Awake::No);
    PlaybackState ended = playing();
    ended.eofReached = true;
    QVERIFY(awakeNeeded(ended, film) == Awake::No);
    PlaybackState buffering = playing();  // a slow network must not turn the screen off
    buffering.buffering = true;
    QVERIFY(awakeNeeded(buffering, film) == Awake::Display);
  }

  void soundLetsTheDisplayTurnOff() {
    QVERIFY(awakeNeeded(playing(), {track(TrackType::Audio, true)}) == Awake::System);
    QVERIFY(awakeNeeded(playing(), {track(TrackType::Audio, true),
                                    track(TrackType::Video, true, true)}) == Awake::System);
    QVERIFY(awakeNeeded(playing(), {track(TrackType::Audio, true),
                                    track(TrackType::Video, false)}) == Awake::System);
    QVERIFY(awakeNeeded(playing(), {track(TrackType::Video, true)}) == Awake::Display);
    // Still opening: tracks not known, then known but none selected.
    QVERIFY(awakeNeeded(playing(), {}) == Awake::Display);
    QVERIFY(awakeNeeded(playing(), {track(TrackType::Audio, false),
                                    track(TrackType::Video, false)}) == Awake::Display);
  }
};

QTEST_GUILESS_MAIN(AwakeTest)
#include "test_awake.moc"
