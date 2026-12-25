// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/AudioChoice.h"

using namespace chobi::core;

namespace {

Track audio(std::int64_t id, const char* language, const char* title = "", bool selected = false) {
  Track t;
  t.id = id;
  t.type = TrackType::Audio;
  t.language = language;
  t.title = title;
  t.selected = selected;
  return t;
}

}  // namespace

class AudioChoiceTest : public QObject {
  Q_OBJECT

 private slots:
  void recognizesCommentaries() {
    for (const char* title : {"Commentary", "Director's commentary (2.0)", "COMMENTAIRE",
                              "Comentario del director", "Kommentar"}) {
      QVERIFY2(isCommentary(audio(1, "eng", title)), title);
    }
    for (const char* title : {"", "Stereo", "Bangla dub", "Surround 5.1"}) {
      QVERIFY2(!isCommentary(audio(1, "eng", title)), title);
    }
  }

  void remembersTheLanguageOfThePick() {
    QCOMPARE(languageToRemember(audio(1, "hin")), std::string("hi"));
    QCOMPARE(languageToRemember(audio(1, "ben", "Bangla dub")), std::string("bn"));
    QVERIFY(languageToRemember(audio(1, "und")).empty());
    QVERIFY(languageToRemember(audio(1, "")).empty());
    QVERIFY(languageToRemember(audio(1, "eng", "Commentary")).empty());
  }

  void carriesOverUnlessItFightsTheLanguage() {
    const std::vector<Track> tracks = {audio(1, "eng"), audio(2, "hin"), audio(3, "hin", "5.1"),
                                       audio(4, "und"), audio(5, "hin", "Commentary")};
    QVERIFY(pickMayCarryOver(tracks, 3, "hi"));
    QVERIFY(!pickMayCarryOver(tracks, 4, "hi"));  // Hindi is there and was asked for
    QVERIFY(pickMayCarryOver(tracks, 4, "bn"));   // no Bangla to prefer
    QVERIFY(pickMayCarryOver(tracks, 4, ""));
    QVERIFY(!pickMayCarryOver(tracks, 5, "hi"));
    QVERIFY(!pickMayCarryOver(tracks, 5, ""));
    QVERIFY(!pickMayCarryOver(tracks, 9, "hi"));  // no such track
  }

  void replacesACommentaryOnlyWhenTheLanguageChoseIt() {
    std::vector<Track> tracks = {audio(1, "eng"), audio(2, "hin", "Commentary", true),
                                 audio(3, "hi-IN"), audio(4, "hin")};
    QCOMPARE(replacementForCommentary(tracks, "hi"), std::int64_t{3});
    tracks[3].isDefault = true;
    QCOMPARE(replacementForCommentary(tracks, "hi"), std::int64_t{4});
    QCOMPARE(replacementForCommentary(tracks, "bn"), std::int64_t{0});  // the file's own default
    QCOMPARE(replacementForCommentary(tracks, ""), std::int64_t{0});

    tracks = {audio(1, "fra"), audio(2, "hin", "Commentary", true), audio(3, "eng")};
    tracks[2].isDefault = true;
    QCOMPARE(replacementForCommentary(tracks, "hi"), std::int64_t{3});
    tracks = {audio(1, "hin", "Commentary", true)};
    QCOMPARE(replacementForCommentary(tracks, "hi"), std::int64_t{0});  // better than silence
    tracks = {audio(1, "hin", "", true), audio(2, "hin", "Commentary")};
    QCOMPARE(replacementForCommentary(tracks, "hi"), std::int64_t{0});
  }
};

QTEST_APPLESS_MAIN(AudioChoiceTest)
#include "test_audio_choice.moc"
