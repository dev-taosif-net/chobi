// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/SubtitleChoice.h"

using namespace chobi::core;

namespace {

Track sub(std::int64_t id, const char* language, bool selected = false) {
  Track t;
  t.id = id;
  t.type = TrackType::Subtitle;
  t.language = language;
  t.selected = selected;
  return t;
}

}  // namespace

class SubtitleChoiceTest : public QObject {
  Q_OBJECT

 private slots:
  void findsTheLanguage() {
    const std::vector<Track> tracks{sub(1, "en", true), sub(2, "fr"), sub(3, "ben")};
    QCOMPARE(secondSubtitle(tracks, "bn"), 3);
    QCOMPARE(secondSubtitle(tracks, "de"), 0);
    QCOMPARE(secondSubtitle(tracks, ""), 0);
  }

  void onlyNextToAnotherLanguage() {
    QCOMPARE(secondSubtitle({sub(1, "en"), sub(2, "bn")}, "bn"), 0);  // none is on
    QCOMPARE(secondSubtitle({sub(1, "bn", true), sub(2, "bn")}, "bn"), 0);
  }

  void prefersTheFullDialogue() {
    std::vector<Track> tracks{sub(1, "en", true), sub(2, "bn"), sub(3, "bn"), sub(4, "bn"),
                              sub(5, "bn")};
    tracks[1].forced = true;
    tracks[2].hearingImpaired = true;
    tracks[3].codec = "hdmv_pgs_subtitle";  // the engine can't show two of those
    QCOMPARE(secondSubtitle(tracks, "bn"), 5);
    tracks.pop_back();
    QCOMPARE(secondSubtitle(tracks, "bn"), 3);
  }
};

QTEST_APPLESS_MAIN(SubtitleChoiceTest)
#include "test_subtitle_choice.moc"
