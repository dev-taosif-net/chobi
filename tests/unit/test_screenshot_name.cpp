// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include <cmath>

#include "core/ScreenshotName.h"

using chobi::core::clipFileName;
using chobi::core::screenshotFileName;

class ScreenshotNameTest : public QObject {
  Q_OBJECT

 private slots:
  void names_data() {
    QTest::addColumn<QString>("title");
    QTest::addColumn<QString>("name");
    const auto row = [](const char* title, const char* name) {
      QTest::newRow(title) << QString::fromUtf8(title) << QString::fromUtf8(name);
    };
    row("Movie", "Movie");
    row("Movie.2024.1080p", "Movie.2024.1080p");
    row("ছবি টেস্ট ✓", "ছবি টেস্ট ✓");
    row("AC/DC: Live? <\"a\\b\"|*>", "AC DC Live a b");
    row("line\nbreak\ttab\x7f", "line break tab");
    row("../../etc/passwd", "etc passwd");
    row("a\u202Egnp.exe\u202C \u2066b\u2069\u200F", "agnp.exe b");  // turn the writing around
    row("a\u0085b\u009F", "ab");
    row("C:\\Windows\\x", "C Windows x");
    row("...hidden. . ", "hidden");
    row("${path} %n", "${path} %n");
    row("", "Chobi");
    row(" ./: ", "Chobi");
    row("con", "_con");
    row("NUL.part1", "_NUL.part1");
    row("Com1 .x", "_Com1 .x");
    row("lpt²", "_lpt²");
    row("Console", "Console");
    row("COM10", "COM10");
    row("Aux Raw", "Aux Raw");
  }

  void names() {
    QFETCH(QString, title);
    QFETCH(QString, name);
    QCOMPARE(QString::fromStdString(screenshotFileName(title.toStdString(), 754.9)),
             name + " 00-12-34.png");
  }

  void timesAndAttempts() {
    QCOMPARE(screenshotFileName("A", 0), std::string("A 00-00-00.png"));
    QCOMPARE(screenshotFileName("A", 3725, 2), std::string("A 01-02-05 (2).png"));
    QCOMPARE(screenshotFileName("A", 100 * 3600), std::string("A 100-00-00.png"));
    QCOMPARE(screenshotFileName("A", -1), std::string("A 00-00-00.png"));
    QCOMPARE(screenshotFileName("A", std::nan("")), std::string("A 00-00-00.png"));
    QCOMPARE(screenshotFileName("A", 1e300).size(), std::string("A 277777-46-40.png").size());
  }

  void clips() {
    QCOMPARE(clipFileName("A: B", 600.4, 660.9), std::string("A B 00-10-00 to 00-11-00.mp4"));
    QCOMPARE(clipFileName("A", 0, 3725, 2), std::string("A 00-00-00 to 01-02-05 (2).mp4"));
  }

  void longTitlesAreCutBetweenCharacters() {
    for (const QString& unit : {QStringLiteral("x"), QString::fromUtf8(u8"ছ"), QString::fromUtf8(u8"🎬")}) {
      const std::string name = screenshotFileName(unit.repeated(300).toStdString(), 1, 999);
      QVERIFY(name.size() > 150 && name.size() < 200);
      const QString text = QString::fromStdString(name);
      QVERIFY(!text.contains(QChar::ReplacementCharacter));
      QVERIFY(text.startsWith(unit) && text.endsWith(" 00-00-01 (999).png"));
    }
  }
};

QTEST_APPLESS_MAIN(ScreenshotNameTest)
#include "test_screenshot_name.moc"
