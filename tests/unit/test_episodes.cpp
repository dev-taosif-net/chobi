// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/Episodes.h"

using namespace chobi::core;

using Names = std::vector<std::string>;

class EpisodesTest : public QObject {
  Q_OBJECT

 private slots:
  // --- Folder order ---------------------------------------------------------------------------

  void naturalOrder() {
    const Names sorted = {"Clip.mkv",
                          "Clip 2.mkv",
                          "clip 9.mkv",
                          "CLIP 10.mkv",
                          "Clip 10b.mkv",
                          "Ep 02.mkv",
                          "ep 3.mp4",
                          "Ep 10.avi",
                          "Ep 99999999999999999999998.mkv",  // no overflow
                          "Ep 99999999999999999999999.mkv",
                          "Éa.mkv",
                          "éb.mkv",
                          "পর্ব ২.mkv",
                          "পর্ব 3.mkv",
                          "পর্ব ১০.mkv"};
    for (std::size_t i = 0; i < sorted.size(); ++i) {
      for (std::size_t j = 0; j < sorted.size(); ++j) {
        QVERIFY2(naturalLess(sorted[i], sorted[j]) == (i < j),
                 (sorted[i] + " / " + sorted[j]).c_str());
      }
    }
  }

  void neverCallsDifferentNamesEqual() {
    const Names same = {"Ep 1.mkv", "ep 1.mkv", "Ep 01.mkv", "Ep ১.mkv", "Ep 1.mp4", "\xFF\xC3.mkv",
                        "\xE0\xA6.mkv", ""};
    for (const std::string& a : same) {
      for (const std::string& b : same) {
        QCOMPARE(naturalLess(a, b) || naturalLess(b, a), a != b);
      }
    }
  }

  void folderListsVideosOnlyAndFindsTheCurrentOne() {
    const FolderVideos v = sortFolderVideos(
        "Ep 2.mkv", {"Ep 10.mkv", "Ep 2.srt", "cover.jpg", "Ep 2.mkv", "Ep 1.MP4", "Ep 3.mkv.part",
                     "._Ep 2.mkv", "noextension"});
    QCOMPARE(v.names, (Names{"Ep 1.MP4", "Ep 2.mkv", "Ep 10.mkv"}));
    QCOMPARE(v.current, std::size_t{1});
  }

  void folderKeepsThePlaceOfAnUnlistedVideo() {
    // Deleted while it was playing, or opened although its extension says nothing.
    FolderVideos v = sortFolderVideos("Ep 2.mkv", {"Ep 3.mkv", "Ep 1.mkv"});
    QCOMPARE(v.names, (Names{"Ep 1.mkv", "Ep 2.mkv", "Ep 3.mkv"}));
    QCOMPARE(v.current, std::size_t{1});
    v = sortFolderVideos("Ep 2.bin", {"Ep 3.mkv", "Ep 2.bin", "Ep 9.bin"});
    QCOMPARE(v.names, (Names{"Ep 2.bin", "Ep 3.mkv"}));
    // Opened with other capitals (Windows): the same file, not its own neighbour.
    v = sortFolderVideos("EP 2.MKV", {"Ep 3.mkv", "Ep 2.mkv", "Ep 1.mkv"});
    QCOMPARE(v.names, (Names{"Ep 1.mkv", "Ep 2.mkv", "Ep 3.mkv"}));
    QCOMPARE(v.current, std::size_t{1});
    QCOMPARE(sortFolderVideos("Ep 2.mkv", {}).names, (Names{"Ep 2.mkv"}));
  }

  // --- Reading an episode from a name ---------------------------------------------------------

  void readsEpisodes_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("series");
    QTest::addColumn<int>("season");
    QTest::addColumn<int>("first");
    QTest::addColumn<int>("last");
    const auto row = [](const char* name, const char* series, int season, int first, int last = 0) {
      QTest::newRow(name) << QString::fromUtf8(name) << QString::fromUtf8(series) << season << first
                          << (last ? last : first);
    };
    row("Show.Name.S01E03.720p.x264-GRP.mkv", "show name", 1, 3);
    row("Show Name - s1e3 - A Title.mkv", "show name", 1, 3);
    row("show_name_S01_E03.mkv", "show name", 1, 3);
    row("Show Name S01.EP03.mkv", "show name", 1, 3);
    row("Show (2024) - S02E11 (1080p).mkv", "show 2024", 2, 11);
    row("The.4400.S01E03.mkv", "the 4400", 1, 3);
    row("24.S01E03.mkv", "24", 1, 3);
    row("1923.S01E03.1080p.mkv", "1923", 1, 3);
    row("Grey's Anatomy S01E03.mkv", "greys anatomy", 1, 3);
    row("Daily.S2024E103.mkv", "daily", 2024, 103);
    row("S01E03.mkv", "", 1, 3);
    row("Show S01E03v2.mkv", "show", 1, 3);
    row("Show.S01E03.5.1.x264.mkv", "show", 1, 3);
    row("Show S01E05.3.Days.Later.mkv", "show", 1, 5);
    row("Show S01E03E04.mkv", "show", 1, 3, 4);
    row("Show S01E03-E05.mkv", "show", 1, 3, 5);
    row("Show S01E03-04.mkv", "show", 1, 3, 4);
    row("Show S01E03-S01E04.mkv", "show", 1, 3, 4);
    row("Show S01E03-1080p.mkv", "show", 1, 3);
    row("Show 1x03.mkv", "show", 1, 3);
    row("Show [1x03] Title.avi", "show", 1, 3);
    row("Show 1x03-1x04.mkv", "show", 1, 3, 4);
    row("Show Season 1 Episode 3.mkv", "show", 1, 3);
    row("Show - Season 01 - Episode 03 - Title.mkv", "show", 1, 3);
    row("Episode 3.mkv", "", -1, 3);
    row("Show Episode #3.mkv", "show", -1, 3);
    row("Show Ep.12 720p.mkv", "show", -1, 12);
    row("Show EP03.mkv", "show", -1, 3);
    row("Show.E03.mkv", "show", -1, 3);
    row("Show - 03.mkv", "show", -1, 3);
    row("[Group] Show - 03 (1080p) [ABCD1234].mkv", "show", -1, 3);
    row("[Group]_Show_-_103v2_[720p].mkv", "show", -1, 103);
    row("Show S2 - 03 [1080p].mkv", "show", 2, 3);
    row("Show.-.03.1080p.WEB.mkv", "show", -1, 3);
    row("Show - 03 - A Title.mkv", "show", -1, 3);
    row("Show \u2013 03.mkv", "show", -1, 3);
    row("Show [03][1080p].mkv", "show", -1, 3);
    row("One Piece - 1080 [1080p].mkv", "one piece", -1, 1080);
    row("আমার নাটক পর্ব ৩.mp4", "আমার নাটক", -1, 3);
    row("আমার নাটক পর্ব-১২.mp4", "আমার নাটক", -1, 12);
    row("আমার নাটক সিজন ২ পর্ব ৩.mp4", "আমার নাটক", 2, 3);
    row("আমার নাটক - ০৩.mp4", "আমার নাটক", -1, 3);
  }

  void readsEpisodes() {
    QFETCH(QString, name);
    const std::optional<EpisodeInfo> e = parseEpisode(name.toStdString());
    QVERIFY(e);
    QTEST(QString::fromStdString(e->series), "series");
    QTEST(e->season, "season");
    QTEST(e->first, "first");
    QTEST(e->last, "last");
  }

  void otherNumbersAreNotEpisodes_data() {
    QTest::addColumn<QString>("name");
    for (const char* name :
         {"Movie.mkv", "Movie 2.mkv", "Movie Part 2.mkv", "Movie 2024.mkv", "Movie - 2024.mkv",
          "Movie (2024).mkv", "Movie [2024].mkv", "Movie.2024.1080p.BluRay.x264.DTS-HD.MA.5.1.mkv",
          "Movie - 1080p.mkv", "Movie - 720p x265 10bit.mkv", "Movie - 10bit.mkv",
          "Movie 1920x1080.mkv", "Movie 16x9.mkv", "Movie 640x480.mkv", "Movie 10x265.mkv",
          "Movie - 5.1.mkv", "Movie AAC2.0 H.264.mkv", "Movie DDP5.1.mkv", "12 Angry Men.mkv",
          "Bruce Willis - 12 Monkeys.mkv", "Movies - 13 Going on 30.mkv", "Movie - 60 fps.mkv",
          "WALL-E 2.mkv", "WALL-E.2008.mkv", "E3 2019.mkv", "Band EP 2019.mkv", "Spider-Man.mkv",
          "Blade Runner 2049.mkv", "Apollo 13.mkv", "Show 2024-03-05.mkv", "03.mkv",
          "03 - Title.mkv", "[03] Title.mkv", "[Group][Show][03].mkv", "Show - 3.mkv",
          "Show - 03.5.mkv", "Show S01E03.5.mkv", "Show S01E03.5.1080p.mkv", "Show S01.mkv",
          "Movie [E12345678].mkv", "IMG_20240305_120000.mp4", "video-1080.mp4", ".mkv", "",
          "\xFF\xFE.mkv"}) {
      QTest::addRow("%s", name) << QString::fromUtf8(name);
    }
  }

  void otherNumbersAreNotEpisodes() {
    QFETCH(QString, name);
    QVERIFY(!parseEpisode(name.toStdString()));
  }

  // --- What plays next ------------------------------------------------------------------------

  void nextEpisode_data() {
    QTest::addColumn<QString>("current");
    QTest::addColumn<QStringList>("others");
    QTest::addColumn<QString>("expected");  // "" for none
    const auto row = [](const char* what, const char* current, const QStringList& others,
                        const char* expected) {
      QTest::newRow(what) << QString::fromUtf8(current) << others << QString::fromUtf8(expected);
    };
    row("next number", "Show S01E03.mkv", {"Show S01E02.mkv", "Show S01E04.mkv", "Show S01E05.mkv"},
        "Show S01E04.mkv");
    row("9 to 10", "Show Ep 9.mkv", {"Show Ep 1.mkv", "Show Ep 10.mkv", "Show Ep 90.mkv"},
        "Show Ep 10.mkv");
    row("bangla", "নাটক পর্ব ৯.mp4", {"নাটক পর্ব ১.mp4", "নাটক পর্ব ১০.mp4"}, "নাটক পর্ব ১০.mp4");
    row("1x03", "Show 1x03.avi", {"Show 1x04.avi"}, "Show 1x04.avi");
    row("dash", "[A] Show - 03 [1080p].mkv", {"[A] Show - 04 [1080p].mkv"},
        "[A] Show - 04 [1080p].mkv");
    row("spelled differently", "show.name.s01e03.mkv", {"Show Name - 1x04 - Title.mp4"},
        "Show Name - 1x04 - Title.mp4");
    row("after a double episode", "Show S01E03-E04.mkv", {"Show S01E04.mkv", "Show S01E05.mkv"},
        "Show S01E05.mkv");
    row("into a double episode", "Show S01E02.mkv", {"Show S01E03E04.mkv"}, "Show S01E03E04.mkv");

    row("another copy only", "Show S01E03 720p.mkv", {"Show S01E03 1080p.mkv"}, "");
    row("same quality", "Show.S01E03.720p.x264-A.mkv",
        {"Show.S01E03.1080p.x265-B.mkv", "Show.S01E04.1080p.x265-B.mkv", "Show.S01E04.720p.x264-A.mkv"},
        "Show.S01E04.720p.x264-A.mkv");
    row("sample", "Show S01E03.mkv", {"Show S01E04 sample.mkv"}, "");
    row("not a video", "Show S01E03.mkv", {"Show S01E04.srt", "Show S01E04.mkv.part"}, "");
    row("missing episode", "Show S01E03.mkv", {"Show S01E05.mkv", "Show S02E01.mkv"}, "");
    row("last one", "Show S01E03.mkv", {"Show S01E01.mkv", "Show S01E02.mkv"}, "");

    row("new season", "Show S01E10.mkv", {"Show S01E09.mkv", "Show S02E02.mkv", "Show S02E01.mkv"},
        "Show S02E01.mkv");
    row("season counts on", "Show S01E10.mkv", {"Show S02E12.mkv", "Show S02E11.mkv"},
        "Show S02E11.mkv");
    row("season start missing", "Show S01E10.mkv", {"Show S02E03.mkv"}, "");
    row("season skipped", "Show S01E10.mkv", {"Show S03E01.mkv"}, "");
    row("after a special", "Show S00E02.mkv", {"Show S01E01.mkv"}, "");
    row("special of next season", "Show S01E10.mkv", {"Show S02E00.mkv", "Show S02E01.mkv"},
        "Show S02E01.mkv");

    row("other series", "Show S01E03.mkv", {"Shower S01E04.mkv", "Other S01E04.mkv"}, "");
    row("remake", "Show (1978) S01E03.mkv", {"Show (2003) S01E04.mkv"}, "");
    row("sequels", "Rocky 2.mkv", {"Rocky 3.mkv"}, "");
    row("films with years", "Movie 2012.mkv", {"Movie 2013.mkv"}, "");
    row("holidays", "Holiday - 2012.mp4", {"Holiday - 2013.mp4"}, "");
    row("actor", "Bruce Willis - 12 Monkeys.mkv", {"Bruce Willis - 13 Hours.mkv"}, "");
    row("numbered films", "Marvel - 01 - Iron Man (2008).mkv", {"Marvel - 02 - Thor (2011).mkv"}, "");
    row("numbered collection", "[01] Alien.mkv", {"[02] Heat.mkv"}, "");
    row("sound", "Movie 5.1.mkv", {"Movie 6.1.mkv", "Movie 5.2.mkv"}, "");
    row("codecs", "Movie x264.mkv", {"Movie x265.mkv"}, "");
    row("codecs glued", "Movie - 10x264.mkv", {"Movie - 10x265.mkv"}, "");
    row("resolutions", "Movie - 720.mkv", {"Movie - 1080.mkv"}, "");
    row("special in between", "Show - 03.mkv", {"Show - 03.5.mkv", "Show - 04.mkv"}, "Show - 04.mkv");
    row("unrelated film", "Show S01E03.mkv", {"The Film 4.mkv", "4.mkv"}, "");
  }

  void nextEpisode() {
    QFETCH(QString, current);
    QFETCH(QStringList, others);
    QFETCH(QString, expected);
    Names entries = {current.toStdString()};
    for (const QString& o : others) entries.push_back(o.toStdString());
    QCOMPARE(QString::fromStdString(findNextEpisode(entries[0], entries).value_or("")), expected);
    std::reverse(entries.begin(), entries.end());  // directory order means nothing
    QCOMPARE(QString::fromStdString(findNextEpisode(entries.back(), entries).value_or("")), expected);
  }
};

QTEST_APPLESS_MAIN(EpisodesTest)
#include "test_episodes.moc"
