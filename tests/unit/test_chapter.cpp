// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/Chapter.h"

using namespace chobi::core;
using Index = std::optional<std::size_t>;

class ChapterTest : public QObject {
  Q_OBJECT

  const std::vector<Chapter> chapters{{0, "Intro"}, {30, ""}, {60, "Credits"}};

 private slots:
  void findsTheChapterAtATime() {
    QCOMPARE(chapterAt(chapters, 0), Index(0));
    QCOMPARE(chapterAt(chapters, 29.9), Index(0));
    QCOMPARE(chapterAt(chapters, 29.999), Index(1));  // where a seek to 30 may well land
    QCOMPARE(chapterAt(chapters, 1000), Index(2));
    QCOMPARE(chapterAt({{10, "Late"}}, 5), Index());
    QCOMPARE(chapterAt({}, 5), Index());
  }

  void findsTheNeighbours() {
    QCOMPARE(chapterAfter(chapters, 0), Index(1));
    QCOMPARE(chapterAfter(chapters, 29.999), Index(2));  // already in the second one
    QCOMPARE(chapterAfter(chapters, 60), Index());
    QCOMPARE(chapterAfter({}, 0), Index());
    QCOMPARE(chapterBefore(chapters, 2), Index(1));
    QCOMPARE(chapterBefore(chapters, 0), Index());
  }

  void chaptersAtOneTimeAreNoTrap() {
    const std::vector<Chapter> twins{{0, "a"}, {30, "b"}, {30, "c"}, {60, "d"}};
    QCOMPARE(chapterAt(twins, 30), Index(2));
    QCOMPARE(chapterAfter(twins, 30), Index(3));
    QCOMPARE(chapterBefore(twins, 2), Index(0));
    QCOMPARE(chapterBefore({{0, "a"}, {0, "b"}}, 1), Index());
  }

  void namesAreOneLineOrANumber() {
    QCOMPARE(chapterName(chapters, 0), std::string("Intro"));
    QCOMPARE(chapterName(chapters, 1), std::string("Chapter 2"));
    const std::vector<Chapter> odd{{0, " \n\t"}, {1, " Two\r\nlines\t "}, {2, u8"সোনার বাংলা"}};
    QCOMPARE(chapterName(odd, 0), std::string("Chapter 1"));
    QCOMPARE(chapterName(odd, 1), std::string("Two lines"));
    QCOMPARE(chapterName(odd, 2), std::string(u8"সোনার বাংলা"));
  }
};

QTEST_APPLESS_MAIN(ChapterTest)
#include "test_chapter.moc"
