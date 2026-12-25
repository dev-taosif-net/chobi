// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include <limits>

#include "core/NowPlaying.h"

using namespace chobi::core;
using Status = NowPlaying::Status;

namespace {

PlaybackState playing() {
  PlaybackState s;
  s.loaded = true;
  s.duration = 100;
  return s;
}

const OpenVideo kVideo{7, "Film", false, true};

}  // namespace

class NowPlayingTest : public QObject {
  Q_OBJECT

 private slots:
  void status() {
    QVERIFY(nowPlaying(playing(), kVideo).status == Status::Playing);
    PlaybackState s = playing();
    s.paused = true;
    QVERIFY(nowPlaying(s, kVideo).status == Status::Paused);
    s = playing();
    s.eofReached = true;  // a moment before mpv reports that it paused there
    QVERIFY(nowPlaying(s, kVideo).status == Status::Paused);
    s = playing();
    s.buffering = true;
    QVERIFY(nowPlaying(s, kVideo).status == Status::Playing);
  }

  void nothingOpen() {
    const NowPlaying now = nowPlaying(PlaybackState{}, kVideo);  // a broken file
    QVERIFY(now.status == Status::Stopped);
    QVERIFY(now.title.empty());
    QCOMPARE(now.duration, 0.0);
    QVERIFY(now.hasNeighbours);  // next still leads on from it
    QVERIFY(nowPlaying(PlaybackState{}, OpenVideo{}) == NowPlaying{});
  }

  void openingTheNextVideo() {
    PlaybackState before = playing();
    before.paused = true;
    before.eofReached = true;
    const NowPlaying now = nowPlaying(before, {8, "Next", true, true});
    QVERIFY(now.status == Status::Playing);
    QCOMPARE(now.title, std::string("Next"));
    QCOMPARE(now.duration, 0.0);  // the engine still has the previous one's
  }

  void oddDurations() {
    PlaybackState s = playing();
    for (double d : {-1.0, std::numeric_limits<double>::infinity(),
                     std::numeric_limits<double>::quiet_NaN()}) {
      s.duration = d;
      QCOMPARE(nowPlaying(s, kVideo).duration, 0.0);
    }
  }

  void everyFieldCounts() {
    const NowPlaying a = nowPlaying(playing(), kVideo);
    NowPlaying b = a;
    QVERIFY(a == b);
    b.title = "Other";
    QVERIFY(a != b);
    b = a;
    b.volume = 50;
    QVERIFY(a != b);
    b = a;
    b.id = 8;
    QVERIFY(a != b);
  }

  void positionIsWrongAfterAJump() {
    RemotePosition p;
    p.tell(10, 1, 1000);
    QVERIFY(!p.isWrong(10, 1000));
    QVERIFY(!p.isWrong(15, 1005));
    QVERIFY(p.isWrong(20, 1005));  // seeked forward
    QVERIFY(p.isWrong(5, 1005));   // and back
    p.tell(20, 2, 1005);
    QVERIFY(!p.isWrong(30, 1010));  // at double speed
    p.tell(30, 0, 1010);
    QVERIFY(!p.isWrong(30, 2000));  // paused
    QVERIFY(p.isWrong(35, 2000));
  }

  void slowDriftAddsUp() {
    RemotePosition p;
    p.tell(0, 1, 0);
    bool wrong = false;
    for (int i = 1; i <= 200 && !wrong; ++i) wrong = p.isWrong(i * 0.09, i * 0.1);  // 10% too slow
    QVERIFY(wrong);
  }
};

QTEST_APPLESS_MAIN(NowPlayingTest)
#include "test_now_playing.moc"
