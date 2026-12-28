// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/Bijoy.h"

using namespace chobi::core;

namespace {

// As a Windows program of the time wrote it.
std::string cp1252(const char* utf8) {
  static const QString high =
      QString::fromUtf8(u8"€\u0081‚ƒ„…†‡ˆ‰Š‹Œ\u008DŽ\u008F\u0090‘’“”•–—˜™š›œ\u009DžŸ");
  std::string out;
  for (QChar c : QString::fromUtf8(utf8)) {
    const qsizetype at = high.indexOf(c);
    out += static_cast<char>(at >= 0 ? 0x80 + at : c.unicode());
  }
  return out;
}

const char kSrt[] =
    u8"1\r\n00:00:01,000 --> 00:00:04,000\r\nAvgvi †mvbvi evsjv\r\n\r\n"
    u8"2\r\n00:00:05,000 --> 00:00:09,000\r\n<i>Avwg †Zvgvq fv‡jvevwm</i>\r\nwww.example.com\r\n";
const char kSrtUnicode[] =
    u8"1\r\n00:00:01,000 --> 00:00:04,000\r\nআমার সোনার বাংলা\r\n\r\n"
    u8"2\r\n00:00:05,000 --> 00:00:09,000\r\n<i>আমি তোমা\u09DF ভালোবাসি</i>\r\nwww.example.com\r\n";

}  // namespace

class BijoyTest : public QObject {
  Q_OBJECT

 private slots:
  void letters_data() {
    QTest::addColumn<QString>("bijoy");
    QTest::addColumn<QString>("unicode");
    const auto add = [](const char* bijoy, const char* unicode) {
      QTest::newRow(bijoy) << QString::fromUtf8(bijoy) << QString::fromUtf8(unicode);
    };
    add(u8"Avgvi †mvbvi evsjv", u8"আমার সোনার বাংলা");
    add(u8"(†iKW©)", u8"(রেকর্ড)");
    add(u8"Kg©KZ©vi", u8"কর্মকর্তার");  // two rephs
    add(u8"we¯ÍvwiZ", u8"বিস্তারিত");
    add(u8"msµvšÍ Z_¨mg~nt", u8"সংক্রান্ত তথ্যসমূহঃ");
    add(u8"†gvt b~iæj", u8"মোঃ নূরুল");
    add(u8"wkÿv", u8"শিক্ষা");
    add(u8"wek¦we`¨vjq", u8"বিশ্ববিদ্যাল\u09DF");
    add(u8"cÖavbgš¿x", u8"প্রধানমন্ত্রী");
    add(u8"K…wlweÁvb", u8"কৃষিবিজ্ঞান");
    add(u8"†mŠ›`h©", u8"সৌন্দর্য");
    add(u8"m¤§vb", u8"সম্মান");
    add(u8"Puv`", u8"চাঁদ");
    add(u8"e¨v¼", u8"ব্যাঙ্ক");
    add(u8"D¾¡j", u8"উজ্জ্বল");
    add(u8"i¨ve", u8"র\u200D\u09CD\u09AFাব");
    add(u8"‰Zix nq bv|", u8"তৈরী হ\u09DF না।");
    add(u8"1971", u8"১৯৭১");
    add(u8"ej‡jb, ÒAvwm|Ó", u8"বললেন, “আসি।”");
    add(u8"evK& ¯^vaxbZv", u8"বাক্\u200C স্বাধীনতা");
    add(u8"", u8"");
    add(u8"†", u8"ে");  // nothing to stand on
    add(u8"©", u8"র্");
  }
  void letters() {
    QFETCH(QString, bijoy);
    QFETCH(QString, unicode);
    const std::string out = bijoyToUnicode(bijoy.toStdString());
    QCOMPARE(QString::fromStdString(out), unicode);
    QCOMPARE(bijoyToUnicode(cp1252(bijoy.toUtf8().constData())), out);
  }

  void otherLanguagesAreLeftAlone_data() {
    QTest::addColumn<QByteArray>("text");
    QTest::newRow("english") << QByteArray(
        "I have never loved anyone very much. Give over, Vivian!");
    QTest::newRow("daggers") << QByteArray(
        u8"See the notes† below‡ and here† for every other term.");
    QTest::newRow("bangla") << QByteArray(u8"আমার সোনার বাংলা † ‡ † vvvv");
    QTest::newRow("french") << QByteArray(
        "\xC9t\xE9, vous avez v\xE9"
        "cu \xE0 No\xEBl et la vie va");
    // Russian in Windows-1251, Chinese in GBK: not UTF-8 either.
    QTest::newRow("russian") << QByteArray(
        "\xCF\xF0\xE8\xE2\xE5\xF2, \x86 \x87 \x86 v \xEA\xE0\xEA");
    QTest::newRow("chinese") << QByteArray("\xC4\xE3\x86\xE1\xBA\xC3\x87\xE5\xCA\xC0\x86\xF6 v");
    QTest::newRow("empty") << QByteArray();
  }
  void otherLanguagesAreLeftAlone() {
    QFETCH(QByteArray, text);
    QVERIFY(!looksLikeBijoy(text.toStdString()));
    const QByteArray srt = "1\n00:00:01,000 --> 00:00:04,000\n" + text + "\n";
    QVERIFY(!convertBijoySubtitles(srt.toStdString(), SubtitleKind::Srt, "F"));
  }

  void convertsSrtInEveryEncoding() {
    QCOMPARE(convertBijoySubtitles(cp1252(kSrt), SubtitleKind::Srt, "F").value_or(""),
             std::string(kSrtUnicode));
    QCOMPARE(convertBijoySubtitles(kSrt, SubtitleKind::Srt, "F").value_or(""),
             std::string(kSrtUnicode));
    QCOMPARE(
        convertBijoySubtitles(u8"\uFEFF" + std::string(kSrt), SubtitleKind::Srt, "F").value_or(""),
        std::string(kSrtUnicode));
    for (bool little : {true, false}) {
      std::string utf16 = little ? "\xFF\xFE" : "\xFE\xFF";
      for (QChar c : QString::fromUtf8(kSrt)) {
        const char low = static_cast<char>(c.unicode() & 0xFF),
                   high = static_cast<char>(c.unicode() >> 8);
        utf16 += little ? low : high;
        utf16 += little ? high : low;
      }
      QCOMPARE(convertBijoySubtitles(utf16, SubtitleKind::Srt, "F").value_or(""),
               std::string(kSrtUnicode));
    }
    // Once is enough.
    QVERIFY(!convertBijoySubtitles(kSrtUnicode, SubtitleKind::Srt, "F"));
  }

  void fontTagsDecide() {
    const std::string srt =
        u8"1\n00:00:01,000 --> 00:00:04,000\n"
        u8"<font face=\"SutonnyMJ\" size=20>Avgvi</font> Have a <b>dove</b>\n";
    QCOMPARE(convertBijoySubtitles(srt, SubtitleKind::Srt, "Anek").value_or(""),
             std::string(u8"1\n00:00:01,000 --> 00:00:04,000\n"
                         u8"<font face=\"Anek\" size=20>আমার</font> Have a <b>dove</b>\n"));
    // The Unicode sister of that font.
    QVERIFY(!convertBijoySubtitles(
        "1\n00:00:01,000 --> 00:00:04,000\n<font face=SutonnyOMJ>Ami</font>\n", SubtitleKind::Srt,
        "Anek"));
  }

  void stylesDecide() {
    const std::string head =
        "[V4+ Styles]\nFormat: Name, Fontname, Fontsize\nStyle: Default,SutonnyMJ,20\nStyle: Eng,Arial,20\n\n"
        "[Events]\nFormat: Layer, Start, End, Style, Name, Text\n";
    const std::string in =
        head +
        u8"Dialogue: 0,0:00:01.00,0:00:02.00,Default,,{\\i1}Avgvi,\\Nevsjv{\\fnArial} Avgvi{\\r} Avwg\n"
        u8"Dialogue: 0,0:00:01.00,0:00:02.00,Eng,,Avgvi, dear{\\fnKarnaphuliMJ}evsjv\n"
        u8"Dialogue: 0,0:00:01.00,0:00:02.00,Default,,{\\p1}m 0 0 l 100 0{\\p0}K\n";
    std::string newHead = head;
    newHead.replace(newHead.find("SutonnyMJ"), 9, "Anek");
    QCOMPARE(
        convertBijoySubtitles(in, SubtitleKind::Ass, "Anek").value_or(""),
        newHead +
            u8"Dialogue: 0,0:00:01.00,0:00:02.00,Default,,{\\i1}আমার,\\Nবাংলা{\\fnArial} Avgvi{\\r} আমি\n"
            u8"Dialogue: 0,0:00:01.00,0:00:02.00,Eng,,Avgvi, dear{\\fnAnek}বাংলা\n"
            u8"Dialogue: 0,0:00:01.00,0:00:02.00,Default,,{\\p1}m 0 0 l 100 0{\\p0}ক\n");
  }

  // Files from anywhere: whatever is in them, nothing may crash.
  void survivesGarbage() {
    std::uint32_t seed = 1;
    const char* const parts[] = {"{",       "}",      "\\fn",      "\\r",  "<font face=",
                                 "\"",      ">",      "</font>",   "MJ",   ",",
                                 "Format:", "Style:", "Dialogue:", "\n",   "-->",
                                 ":",       "\\",     "\xFF\xFE",  "text", "name, fontname",
                                 "\x86",    "v",      "\xE0\xA6",  "\\p1"};
    for (int i = 0; i < 20000; ++i) {
      std::string file;
      for (int k = 0; k < 24; ++k) {
        seed = seed * 1664525u + 1013904223u;
        file += parts[(seed >> 16) % std::size(parts)];
      }
      for (SubtitleKind kind : {SubtitleKind::Srt, SubtitleKind::Vtt, SubtitleKind::Ass}) {
        convertBijoySubtitles(file, kind, "F");
      }
    }
  }
};

QTEST_APPLESS_MAIN(BijoyTest)
#include "test_bijoy.moc"
