// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/SubtitleFinder.h"

using namespace chobi::core;

namespace {

std::vector<std::string> names(const std::vector<SubtitleCandidate>& found) {
  std::vector<std::string> out;
  for (const auto& c : found) out.push_back(c.fileName);
  return out;
}

QStringList q(const std::vector<std::string>& v) {
  QStringList out;
  for (const auto& s : v) out << QString::fromStdString(s);
  return out;
}

SubtitleMatchOptions prefs(std::vector<std::string> langs) {
  SubtitleMatchOptions o;
  o.preferredLanguages = std::move(langs);
  return o;
}

}  // namespace

class SubtitleFinderTest : public QObject {
  Q_OBJECT

 private slots:
  void specExamples() {
    const std::vector<std::string> dir = {"Movie.mkv", "Movie.srt", "Movie.en.srt",
                                          "Movie.en-US.srt", "Movie.ass", "Movie.bn.srt"};
    const auto found = findSubtitles("Movie.mkv", dir, prefs({"en"}));
    QCOMPARE(q(names(found)), (QStringList{"Movie.en.srt", "Movie.en-US.srt", "Movie.ass",
                                           "Movie.srt", "Movie.bn.srt"}));
    QCOMPARE(found[0].language, std::string("en"));
    QCOMPARE(found[1].languageTag, std::string("en-US"));
  }

  void preferredLanguageWinsAndOrderIsStable() {
    const std::vector<std::string> dir = {"Movie.srt", "Movie.en.srt", "Movie.bn.srt"};
    QCOMPARE(q(names(findSubtitles("Movie.mkv", dir, prefs({"bn", "en"})))),
             (QStringList{"Movie.bn.srt", "Movie.en.srt", "Movie.srt"}));
    // Directory order must not matter.
    const std::vector<std::string> shuffled = {"Movie.bn.srt", "Movie.srt", "Movie.en.srt"};
    QCOMPARE(q(names(findSubtitles("Movie.mkv", shuffled, prefs({"bn", "en"})))),
             (QStringList{"Movie.bn.srt", "Movie.en.srt", "Movie.srt"}));
  }

  void untaggedBeforeOtherLanguages() {
    const std::vector<std::string> dir = {"Movie.fr.srt", "Movie.srt", "Movie.de.srt"};
    QCOMPARE(q(names(findSubtitles("Movie.mkv", dir, prefs({"en"})))),
             (QStringList{"Movie.srt", "Movie.de.srt", "Movie.fr.srt"}));
  }

  void rejectsUnrelatedFiles() {
    const std::vector<std::string> dir = {
        "Movie2.srt",       "Movie Part2.srt", "Movie.Part2.srt", "Other.srt",
        "Movie.1080p.srt",  "Movie.mkv.txt",   "Movie.sub.txt",   "movie.en.srt.bak",
        "Movie.en.fr.srt",  ".srt",            "Movie..srt",      "Movie.en.srt.mkv"};
    QVERIFY(findSubtitles("Movie.mkv", dir, prefs({"en"})).empty());
  }

  void acceptsFlagsAndNames() {
    const std::vector<std::string> dir = {"Movie.en.forced.srt", "Movie.English.srt",
                                          "Movie.sdh.en.srt", "Movie.mkv.srt"};
    const auto found = findSubtitles("Movie.mkv", dir, prefs({"en"}));
    QCOMPARE(q(names(found)), (QStringList{"Movie.English.srt", "Movie.sdh.en.srt",
                                           "Movie.en.forced.srt", "Movie.mkv.srt"}));
    QVERIFY(found[2].forced);
    QVERIFY(found[1].hearingImpaired);
  }

  void formatPriority() {
    const std::vector<std::string> dir = {"Movie.vtt", "Movie.srt", "Movie.ssa", "Movie.ass"};
    QCOMPARE(q(names(findSubtitles("Movie.mkv", dir, {}))),
             (QStringList{"Movie.ass", "Movie.ssa", "Movie.srt", "Movie.vtt"}));
  }

  void caseFoldingRanksBelowExactCase() {
    const std::vector<std::string> dir = {"movie.EN.SRT", "Movie.en.srt"};
    const auto found = findSubtitles("Movie.mkv", dir, prefs({"en"}));
    QCOMPARE(q(names(found)), (QStringList{"Movie.en.srt", "movie.EN.SRT"}));
    QVERIFY(found[0].exactCase);
    QVERIFY(!found[1].exactCase);
  }

  void unicodeAndSpaces() {
    const std::string video = u8"ছবি টেস্ট ✓ Movie.mkv";
    const std::vector<std::string> dir = {u8"ছবি টেস্ট ✓ Movie.bn.srt",
                                          u8"ছবি টেস্ট ✓ Movie.srt", u8"ছবি টেস্ট.srt"};
    QCOMPARE(q(names(findSubtitles(video, dir, prefs({"bn"})))),
             (QStringList{QString::fromUtf8(u8"ছবি টেস্ট ✓ Movie.bn.srt"),
                          QString::fromUtf8(u8"ছবি টেস্ট ✓ Movie.srt")}));
  }

  void dotsInVideoName() {
    const std::vector<std::string> dir = {"The.Movie.2020.1080p.en.srt",
                                          "The.Movie.2020.1080p.srt", "The.Movie.2020.srt"};
    QCOMPARE(q(names(findSubtitles("The.Movie.2020.1080p.mkv", dir, prefs({"en"})))),
             (QStringList{"The.Movie.2020.1080p.en.srt", "The.Movie.2020.1080p.srt"}));
  }

  static QStringList fromFolders(const std::string& video, const std::vector<std::string>& beside,
                                 const std::vector<SubtitleFolder>& folders) {
    QStringList out;
    for (const auto& c : findSubtitles(video, beside, prefs({"bn", "en"}), folders)) {
      out << QString::fromStdString(c.folder.empty() ? c.fileName : c.folder + "/" + c.fileName);
    }
    return out;
  }

  void subtitleFolderNames() {
    for (const char* name : {"Subs", "subs", "SUBS", "Subtitles", "subtitles", "Sub"}) {
      QVERIFY2(isSubtitleFolderName(name), name);
    }
    for (const char* name : {"", "Substance", "Subs2", "My Subs", "Submarine", "Sample"}) {
      QVERIFY2(!isSubtitleFolderName(name), name);
    }
    QVERIFY(isFolderOfVideo("Show.S01E01.mkv", "Show.S01E01"));
    QVERIFY(isFolderOfVideo("Show.S01E01.mkv", "show.s01e01"));
    QVERIFY(isFolderOfVideo("Show.S01E01.mkv", "Show.S01E01.mkv"));
    QVERIFY(!isFolderOfVideo("Show.S01E01.mkv", "Show.S01E011"));
    QVERIFY(!isFolderOfVideo("Show.S01E01.mkv", "Show"));
    QVERIFY(!isFolderOfVideo("", ""));
  }

  void folderSharedWithOtherVideosNeedsTheVideosName() {
    const SubtitleFolder subs{"Subs", false,
                              {"Show.S01E01.en.srt", "Show.S01E02.en.srt", "English.srt", "bn.srt"}};
    QCOMPARE(fromFolders("Show.S01E01.mkv", {}, {subs}), QStringList{"Subs/Show.S01E01.en.srt"});
  }

  void folderOfThisVideoMayNameOnlyTheLanguage() {
    const SubtitleFolder subs{"Subs/Show.S01E01", true,
                              {"3_English.srt", "10_English.srt", "2_English.srt", "bn.srt",
                               "notes.srt", "2.srt", "Show.S01E02.en.srt", "Other Movie.srt",
                               "English French.srt", "English.txt", "Commentary.srt", "1917.srt"}};
    QCOMPARE(fromFolders("Show.S01E01.mkv", {}, {subs}),
             (QStringList{"Subs/Show.S01E01/bn.srt", "Subs/Show.S01E01/2_English.srt",
                          "Subs/Show.S01E01/3_English.srt", "Subs/Show.S01E01/10_English.srt"}));
  }

  void besideTheVideoOnlyItsNameCounts() {
    QCOMPARE(fromFolders("Movie.mkv", {"Movie.mkv", "English.srt", "2_English.srt"}, {}),
             QStringList());
  }

  void nextToTheVideoWinsAtEqualLanguage() {
    const SubtitleFolder subs{"Subs", true, {"Movie.srt", "English.srt", "Bangla.srt"}};
    QCOMPARE(fromFolders("Movie.mkv", {"Movie.srt", "Movie.en-US.srt"}, {subs}),
             (QStringList{"Subs/Bangla.srt", "Movie.en-US.srt", "Subs/English.srt", "Movie.srt",
                          "Subs/Movie.srt"}));
    // A forced one has only the few lines in another language.
    QCOMPARE(fromFolders("Movie.mkv", {"Movie.en.forced.srt"}, {{"Subs", true, {"English.srt"}}}),
             (QStringList{"Subs/English.srt", "Movie.en.forced.srt"}));
  }

  void languageNames_data() {
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("language");  // "" when it isn't accepted
    QTest::addColumn<QString>("title");
    QTest::newRow("name") << "English.srt" << "en" << "English";
    QTest::newRow("number") << "2_English.srt" << "en" << "English";
    QTest::newRow("number, dot") << "02. english.srt" << "en" << "English";
    QTest::newRow("code") << "bn.srt" << "bn" << "Bangla";
    QTest::newRow("three letters") << "ben.ass" << "bn" << "Bangla";
    QTest::newRow("region") << "pt-BR.srt" << "pt-BR" << "Portuguese";
    QTest::newRow("name and code") << "English.eng.srt" << "en" << "English";
    QTest::newRow("SDH") << "3_English (SDH).srt" << "en" << "SDH";
    QTest::newRow("SDH twice") << "SDH.eng.HI.srt" << "en" << "SDH";
    QTest::newRow("underscore") << "English_SDH.srt" << "en" << "SDH";
    QTest::newRow("forced") << "eng-forced.srt" << "en" << "forced";
    QTest::newRow("Hindi, not hearing-impaired") << "hi.srt" << "hi" << "Hindi";
    QTest::newRow("hearing-impaired first") << "HI.eng.srt" << "en" << "HI";
    QTest::newRow("Hindi twice") << "hi.Hindi.srt" << "hi" << "Hindi";
    QTest::newRow("Hindi and another") << "Hindi.eng.srt" << "" << "";
    QTest::newRow("less common name") << "12_Croatian.srt" << "hr" << "Croatian";
    QTest::newRow("less common name and code") << "Bulgarian.bul.srt" << "bg" << "Bulgarian";
    QTest::newRow("other name") << "Filipino.srt" << "tl" << "Tagalog";
    QTest::newRow("variant") << "Latin American.spa.srt" << "es" << "Latin American";
    QTest::newRow("script") << "Simplified.chi.srt" << "zh" << "Simplified";
    QTest::newRow("copy") << "English (2).srt" << "en" << "2";
    QTest::newRow("number only") << "2.srt" << "" << "";
    QTest::newRow("no language") << "forced.srt" << "" << "";
    QTest::newRow("two languages") << "en.fr.srt" << "" << "";
    QTest::newRow("another film") << "The English Patient.srt" << "" << "";
    QTest::newRow("episode") << "English.S01E02.srt" << "" << "";
    QTest::newRow("no name") << ".srt" << "" << "";
    QTest::newRow("no extension") << "English" << "" << "";
  }

  void languageNames() {
    QFETCH(QString, file);
    QFETCH(QString, language);
    QFETCH(QString, title);
    const auto found =
        findSubtitles("Movie.mkv", {}, {}, {{"Subs", true, {file.toStdString()}}});
    QCOMPARE(found.empty(), language.isEmpty());
    if (found.empty()) return;
    QCOMPARE(QString::fromStdString(found[0].languageTag), language);
    QCOMPARE(QString::fromStdString(found[0].title), title);
    QCOMPARE(found[0].hearingImpaired, title == "SDH" || title == "HI");
    QCOMPARE(found[0].forced, title == "forced");
  }

  void stemHelper() {
    QCOMPARE(std::string(fileStem("a.b.mkv")), std::string("a.b"));
    QCOMPARE(std::string(fileStem("noext")), std::string("noext"));
    QCOMPARE(std::string(fileStem(".hidden")), std::string(".hidden"));
  }
};

QTEST_APPLESS_MAIN(SubtitleFinderTest)
#include "test_subtitle_finder.moc"
