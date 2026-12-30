// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include <QDirIterator>
#include <QRegularExpression>

#include "core/SubtitleLook.h"
#include "core/Text.h"
#include "core/TextTables.h"

using namespace chobi::core;

class TextTest : public QObject {
  Q_OBJECT

 private slots:
  void cleanup() { setUiLanguage(UiLanguage::English); }

  void fillsInValues() {
    QCOMPARE(chobi::core::tr("Volume %1%", {"50"}), std::string("Volume 50%"));
    QCOMPARE(chobi::core::tr("%2 and %1", {"a", "%1"}), std::string("%1 and a"));
    QCOMPARE(chobi::core::tr("%1 of %2", {"3"}), std::string("3 of %2"));
    QCOMPARE(chobi::core::tr("100%"), std::string("100%"));
    setUiLanguage(UiLanguage::Bangla);
    QCOMPARE(chobi::core::tr("Volume %1%", {"50"}), std::string(u8"ভলিউম 50%"));
    QCOMPARE(chobi::core::tr("%1 of %2", {"3", "9"}), std::string(u8"9-এর মধ্যে 3"));
    QCOMPARE(chobi::core::tr("Klingon"), std::string("Klingon"));
  }

  void shortcutsStay() {
    QCOMPARE(translation("Off\tS"), std::string());
    setUiLanguage(UiLanguage::Bangla);
    QCOMPARE(translation("Off\tS"), std::string(u8"বন্ধ\tS"));
    QCOMPARE(translation("Klingon\tS"), std::string());
  }

  void choosesTheLanguage() {
    QCOMPARE(uiLanguageFor("", "bn-BD"), UiLanguage::Bangla);
    QCOMPARE(uiLanguageFor("", "en-US"), UiLanguage::English);
    QCOMPARE(uiLanguageFor("", ""), UiLanguage::English);
    QCOMPARE(uiLanguageFor("en", "bn-BD"), UiLanguage::English);
    QCOMPARE(uiLanguageFor("bn", "en-US"), UiLanguage::Bangla);
    QCOMPARE(uiLanguageFor("tlh", "bn"), UiLanguage::English);
  }

  // Every text in the code has a translation, with the same places for values.
  void nothingIsMissing() {
    // tr(, then string literals.
    const QRegularExpression call(
        QStringLiteral("\\btr\\(\\s*((?:\"(?:[^\"\\\\]|\\\\.)*\"\\s*)+)"));
    const QRegularExpression literal(QStringLiteral("\"((?:[^\"\\\\]|\\\\.)*)\""));
    const QRegularExpression place(QStringLiteral("%\\d"));
    const auto places = [&](const QString& s) {
      QStringList out;
      for (auto it = place.globalMatch(s); it.hasNext();) out << it.next().captured();
      out.sort();
      return out;
    };
    int count = 0;
    QStringList problems;
    QDirIterator files(QStringLiteral(CHOBI_SOURCE_DIR), {"*.cpp", "*.h"}, QDir::Files,
                       QDirIterator::Subdirectories);
    while (files.hasNext()) {
      QFile file(files.next());
      QVERIFY(file.open(QIODevice::ReadOnly));
      const QString code = QString::fromUtf8(file.readAll());
      for (auto calls = call.globalMatch(code); calls.hasNext();) {
        QString text;
        const QString literals = calls.next().captured(1);
        for (auto it = literal.globalMatch(literals); it.hasNext();) text += it.next().captured(1);
        text = text.section(QStringLiteral("\\t"), 0, 0);
        const std::string_view found = banglaText(text.toStdString());
        const QString bangla =
            QString::fromUtf8(found.data(), static_cast<qsizetype>(found.size()));
        ++count;
        if (bangla.isEmpty() || places(bangla) != places(text)) {
          problems << QFileInfo(file).fileName() + QStringLiteral(": ") + text;
        }
      }
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    QVERIFY(count > 150);
    // These come from tables.
    for (const SubtitleColor& c : kSubtitleColors) QVERIFY2(!banglaText(c.name).empty(), c.name);
    for (const SubtitleBackground& b : kSubtitleBackgrounds) {
      QVERIFY2(!banglaText(b.name).empty(), b.name);
    }
  }
};

QTEST_APPLESS_MAIN(TextTest)
#include "test_text.moc"
