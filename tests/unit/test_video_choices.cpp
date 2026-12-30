// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/VideoChoices.h"

using namespace chobi::core;

class VideoChoicesTest : public QObject {
  Q_OBJECT

  static Track subtitle(std::int64_t id, std::string file = {}, int stream = 0) {
    Track t;
    t.type = TrackType::Subtitle;
    t.id = id;
    t.external = !file.empty();
    t.externalFile = std::move(file);
    t.streamIndex = stream;
    return t;
  }

 private slots:
  void nothingSetIsNothingToKeep() {
    QVERIFY(VideoChoices{}.empty());
    QCOMPARE(serialize({}), std::string());
    QVERIFY(parseVideoChoices("").empty());
  }

  void roundTrip() {
    VideoChoices c;
    c.subtitleDelay = -2.5;
    c.audioTrack = 3;
    c.subtitle = "0:My film = the best.bn.srt";
    c.aspectRatio = 16.0 / 9;
    c.zoom = 1.3;
    c.rotation = 270;
    c.brightness = -15;
    c.contrast = 100;
    c.deinterlace = true;
    QVERIFY(!c.empty());
    QVERIFY(parseVideoChoices(serialize(c)) == c);

    // Each one by itself makes a difference, and comes back alone.
    for (const std::string text : {"delay=0.1", "audio=2", "aspect=4:3", "zoom=1.1", "rotate=90",
                                   "brightness=5", "contrast=-5", "deinterlace=1", "subtitle=#2"}) {
      const VideoChoices one = parseVideoChoices(text);
      QVERIFY2(!one.empty(), text.c_str());
      QCOMPARE(serialize(one), text);
    }
  }

  void whatMakesNoSenseIsLeftOut() {
    for (const char* text : {"delay=abc", "delay=nan", "delay=inf", "audio=-1", "audio=1.5",
                             "aspect=7:1", "zoom=", "rotate=45", "rotate=360", "brightness=x",
                             "deinterlace=2", "unknown=5", "=", "no equals", "delay", "  "}) {
      QVERIFY2(parseVideoChoices(text).empty(), text);
    }
    const VideoChoices c =
        parseVideoChoices("future=1 rotate=90 zoom=99 delay=-900 brightness=-500");
    QCOMPARE(c.rotation, 90);
    QCOMPARE(c.zoom, 3.0);
    QCOMPARE(c.subtitleDelay, -60.0);
    QCOMPARE(c.brightness, -100);
  }

  void subtitlesAreFoundAgain() {
    // Another file came into the folder: the numbers move, the names don't.
    const std::vector<Track> before = {subtitle(1), subtitle(2, "/v/film.bn.srt")};
    const std::vector<Track> after = {subtitle(1), subtitle(2, "/v/film.ar.srt"),
                                      subtitle(3, "C:\\v\\film.bn.srt")};
    QCOMPARE(subtitleNamed(after, subtitleName(before[1])), std::int64_t{3});
    QCOMPARE(subtitleNamed(after, subtitleName(before[0])), std::int64_t{1});
    QCOMPARE(subtitleNamed({subtitle(1)}, subtitleName(before[1])), std::int64_t{0});
    QCOMPARE(subtitleNamed(after, ""), std::int64_t{0});
    // Several languages in one .idx file.
    const std::vector<Track> idx = {subtitle(1, "/v/film.idx", 0), subtitle(2, "/v/film.idx", 1)};
    QCOMPARE(subtitleNamed(idx, subtitleName(idx[1])), std::int64_t{2});
    // The number of an audio track is something else.
    Track audio;
    audio.type = TrackType::Audio;
    audio.id = 1;
    QCOMPARE(subtitleNamed({audio}, "#1"), std::int64_t{0});
  }
};

QTEST_APPLESS_MAIN(VideoChoicesTest)
#include "test_video_choices.moc"
