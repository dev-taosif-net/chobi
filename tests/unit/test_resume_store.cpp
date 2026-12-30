// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include <limits>

#include "core/ResumeStore.h"

using namespace chobi::core;

namespace {

constexpr std::int64_t kDay = 24 * 60 * 60;
constexpr std::int64_t kT0 = 1'800'000'000;  // an arbitrary "now" (2027)

}  // namespace

class ResumeStoreTest : public QObject {
  Q_OBJECT

 private slots:
  void policy() {
    QVERIFY(!ResumeStore::shouldRemember(10, 3600));    // too early
    QVERIFY(ResumeStore::shouldRemember(600, 3600));
    QVERIFY(!ResumeStore::shouldRemember(3500, 3600));  // > 95%: finished
    QVERIFY(ResumeStore::shouldRemember(120, 0));       // unknown duration
  }

  void recordLookupForget() {
    ResumeStore s;
    const std::string key = ResumeStore::makeKey("Movie.mkv", 123456);
    s.record(key, "/v/Movie.mkv", 600, 3600, kT0);
    QCOMPARE(s.lookup(key, kT0).value_or(-1), 600.0);
    QCOMPARE(s.entries().front().path, std::string("/v/Movie.mkv"));
    s.record(key, "/v/Movie.mkv", 3590, 3600, kT0);  // watched to the end
    QVERIFY(!s.lookup(key, kT0));
  }

  void expiresAfterSevenDays() {
    QCOMPARE(ResumeStore::kRetentionSeconds, 7 * kDay);
    ResumeStore s;
    s.record("k", "/v/a.mkv", 600, 0, kT0);
    QVERIFY(s.lookup("k", kT0 + 6 * kDay));       // day 6: still there
    QVERIFY(s.lookup("k", kT0 + 7 * kDay));       // exactly 7 days: still there
    QVERIFY(!s.lookup("k", kT0 + 7 * kDay + 1));  // a second later: gone
    QVERIFY(!s.pruneExpired(kT0 + 7 * kDay));
    QVERIFY(s.pruneExpired(kT0 + 7 * kDay + 1));
    QCOMPARE(s.size(), std::size_t{0});
  }

  void watchingAgainRestartsTheSevenDays() {
    ResumeStore s;
    s.record("k", "/v/a.mkv", 600, 0, kT0);
    s.record("k", "/v/a.mkv", 900, 0, kT0 + 5 * kDay);  // watched again on day 5
    QCOMPARE(s.lookup("k", kT0 + 11 * kDay).value_or(-1), 900.0);  // 6 days after that
    QVERIFY(!s.lookup("k", kT0 + 13 * kDay));
  }

  void roundTripWithAwkwardNames() {
    ResumeStore s;
    const std::string a = ResumeStore::makeKey(u8"ছবি ✓ tab\tnew\nline\\.mkv", 42);
    const std::string pathA = u8"/media/ছবি/ছবি ✓ tab\tnew\nline\\.mkv";
    const std::string b = ResumeStore::makeKey("plain.mp4", 7);
    s.record(a, pathA, 61.27, 0, kT0);
    s.record(b, "C:/Videos/plain.mp4", 95.5, 1000, kT0 + 10);
    ResumeStore t;
    t.parse(s.serialize(), kT0 + 20);
    QCOMPARE(t.size(), std::size_t{2});
    QCOMPARE(t.lookup(a, kT0 + 20).value_or(-1), 61.3);  // stored with one decimal
    QCOMPARE(t.entries()[0].path, pathA);
    QCOMPARE(t.entries()[0].updatedAt, kT0);
    QCOMPARE(t.entries()[1].updatedAt, kT0 + 10);
    QCOMPARE(t.lookup(b, kT0 + 20).value_or(-1), 95.5);
    QCOMPARE(t.entries()[0].duration, 0.0);  // unknown
    QCOMPARE(t.entries()[1].duration, 1000.0);
    QCOMPARE(t.serialize(), s.serialize());
  }

  void migratesVersion1Files() {
    ResumeStore s;
    s.parse("chobi-resume 1\n120.5\t10:old.mkv\n", kT0);
    QCOMPARE(s.lookup("10:old.mkv", kT0).value_or(-1), 120.5);
    QCOMPARE(s.entries().front().updatedAt, kT0);  // full 7 days from the upgrade
    QVERIFY(s.entries().front().path.empty());     // unknown path: only expiry applies
    QVERIFY(s.serialize().rfind("chobi-resume 5\n", 0) == 0);
  }

  void migratesVersion2Files() {
    ResumeStore s;
    s.parse("chobi-resume 2\n120.5\t" + std::to_string(kT0 - kDay) + "\t10:a.mkv\t/v/a.mkv\n", kT0);
    QCOMPARE(s.size(), std::size_t{1});
    const ResumeStore::Entry& e = s.entries().front();
    QCOMPARE(e.position, 120.5);
    QCOMPARE(e.updatedAt, kT0 - kDay);
    QCOMPARE(e.path, std::string("/v/a.mkv"));
    QCOMPARE(e.duration, 0.0);
    QCOMPARE(s.serialize(), "chobi-resume 5\n120.5\t" + std::to_string(kT0 - kDay) +
                                "\t10:a.mkv\t/v/a.mkv\t0.0\t\t\n");
  }

  void migratesVersion3Files() {
    ResumeStore s;
    s.parse("chobi-resume 3\n120.5\t" + std::to_string(kT0) + "\t10:a.mkv\t/v/a.mkv\t900.0\n", kT0);
    QCOMPARE(s.size(), std::size_t{1});
    QCOMPARE(s.entries().front().duration, 900.0);
    QVERIFY(s.entries().front().fingerprint.empty());
  }

  void migratesVersion4Files() {
    ResumeStore s;
    s.parse(
        "chobi-resume 4\n120.5\t" + std::to_string(kT0) + "\t10:a.mkv\t/v/a.mkv\t900.0\t10-abc\n",
        kT0);
    QCOMPARE(s.size(), std::size_t{1});
    QCOMPARE(s.entries().front().fingerprint, std::string("10-abc"));
    QVERIFY(s.entries().front().choices.empty());
  }

  void choicesAreKeptWithThePosition() {
    VideoChoices rotated;
    rotated.rotation = 90;
    rotated.subtitle = "0:a\tb.srt";
    ResumeStore s;
    s.record("k", "/k", 600, 3600, kT0, "f", rotated);
    ResumeStore t;
    t.parse(s.serialize(), kT0);
    QVERIFY(t.find("k")->choices == rotated);
    QCOMPARE(t.lookup("k", kT0).value_or(-1), 600.0);
    s.rename("k", "new", "/new");
    QVERIFY(s.find("new")->choices == rotated);
    s.record("new", "/new", 700, 3600, kT0);  // back to normal
    QVERIFY(s.find("new")->choices.empty());
  }

  // Watched to the end, or hardly begun: it starts at the beginning, but as it was set up.
  void choicesStayWithoutAPosition() {
    VideoChoices c;
    c.audioTrack = 2;
    ResumeStore s;
    s.record("k", "/k", 3590, 3600, kT0, "f", c);
    s.record("new", "/new", 3, 3600, kT0, "g", c);
    s.record("nothing set", "/n", 3, 3600, kT0, "h");
    QCOMPARE(s.size(), std::size_t{2});
    QVERIFY(!s.lookup("k", kT0));
    QCOMPARE(s.find("k")->choices.audioTrack, std::int64_t{2});
    QVERIFY(s.unfinished(kT0).empty());  // not on the start screen
    ResumeStore t;
    t.parse(s.serialize(), kT0);
    QCOMPARE(t.serialize(), s.serialize());
    QVERIFY(t.pruneExpired(kT0 + 8 * kDay));
    QCOMPARE(t.size(), std::size_t{0});
    s.record("k", "/k", 3590, 3600, kT0, "f");
    QVERIFY(!s.find("k"));
  }

  void findsAFileByItsFingerprint() {
    ResumeStore s;
    s.record("10:a.mkv", "/v/a.mkv", 600, 3600, kT0, "10-abc");
    s.record("10:b.mkv", "/v/b.mkv", 700, 3600, kT0, "10-def");
    s.record("100:c.mkv", "/v/c.mkv", 800, 3600, kT0, "100-abc");
    s.record("10:old.mkv", "/v/old.mkv", 900, 3600, kT0);
    QCOMPARE(s.withSize(10).size(), std::size_t{2});
    QCOMPARE(s.withSize(10).front().key, std::string("10:b.mkv"));  // the newest
    QVERIFY(s.withSize(1).empty());

    s.record("10:a.mkv", "/v/a.mkv", 650, 3600, kT0 + 1);  // known already
    QCOMPARE(s.find("10:a.mkv")->fingerprint, std::string("10-abc"));

    ResumeStore t;
    t.parse(s.serialize(), kT0 + 1);
    QCOMPARE(t.serialize(), s.serialize());

    s.rename("10:a.mkv", "10:new.mkv", "/w/new.mkv");
    QVERIFY(!s.find("10:a.mkv"));
    QCOMPARE(s.lookup("10:new.mkv", kT0 + 1).value_or(-1), 650.0);
    QCOMPARE(s.find("10:new.mkv")->path, std::string("/w/new.mkv"));
    QCOMPARE(s.find("10:new.mkv")->updatedAt, kT0 + 1);  // no new 7 days
    QCOMPARE(s.size(), std::size_t{4});
    s.rename("gone", "x", "/x");
    QCOMPARE(s.size(), std::size_t{4});
  }

  void aLostFileKeepsOnlyItsFingerprint() {
    ResumeStore s;
    s.record("10:secret.mkv", "/v/secret.mkv", 600, 3600, kT0, "10-abc");
    s.record("10:old.mkv", "/v/old.mkv", 600, 3600, kT0);
    s.detach("10:secret.mkv");
    s.detach("10:old.mkv");
    QCOMPARE(s.size(), std::size_t{1});
    QCOMPARE(s.withSize(10).front().position, 600.0);
    QVERIFY(s.serialize().find("secret") == std::string::npos);
    QVERIFY(s.unfinished(kT0).empty());  // nothing to offer
    QVERIFY(s.pruneExpired(kT0 + 8 * kDay));
  }

  void aBadDurationCostsOnlyTheDuration() {
    ResumeStore s;
    const std::string t = std::to_string(kT0);
    for (const char* duration : {"", "abc", "-5", "nan", "inf"}) {
      s.parse("chobi-resume 4\n50\t" + t + "\tk\t/a\t" + duration + "\t\n", kT0);
      QCOMPARE(s.lookup("k", kT0).value_or(-1), 50.0);
      QCOMPARE(s.entries().front().duration, 0.0);
    }
    s.record("k", "/a", 60, std::numeric_limits<double>::infinity(), kT0);
    QCOMPARE(s.entries().front().duration, 0.0);
  }

  void unfinishedNewestFirst() {
    ResumeStore s;
    s.record("old", "/v/old", 600, 3600, kT0 - 8 * kDay);
    s.record("clock was ahead", "/v/ahead", 600, 3600, kT0 + 50);
    s.record("first", "/v/first", 600, 3600, kT0);
    s.record("no path", "", 600, 3600, kT0);
    s.record("second", "/v/second", 600, 0, kT0);
    s.record("done", "/v/done", 600, 3600, kT0);
    s.record("done", "/v/done", 3590, 3600, kT0);
    s.record("first", "/v/first", 700, 3600, kT0 + 1);
    std::vector<std::string> keys;
    for (const ResumeStore::Entry& e : s.unfinished(kT0 + 60)) keys.push_back(e.key);
    QCOMPARE(keys, std::vector<std::string>({"clock was ahead", "first", "second"}));
    QCOMPARE(s.size(), std::size_t{5});  // looking changes nothing
  }

  void timesFromAWrongClockStillExpire() {
    ResumeStore s;
    s.parse("chobi-resume 2\n50\t9999999999999\tahead\t/a\n50\t-9223372036854775808\tbefore\t/b\n",
            kT0);
    QCOMPARE(s.lookup("ahead", kT0).value_or(-1), 50.0);
    QVERIFY(!s.lookup("ahead", kT0 + ResumeStore::kRetentionSeconds + 1));
    QVERIFY(!s.lookup("before", kT0));
  }

  void capacityEvictsLeastRecent() {
    ResumeStore s(3);
    for (int i = 0; i < 5; ++i) s.record("k" + std::to_string(i), "", 100 + i, 0, kT0);
    QCOMPARE(s.size(), std::size_t{3});
    QVERIFY(!s.lookup("k0", kT0));
    QVERIFY(!s.lookup("k1", kT0));
    QVERIFY(s.lookup("k4", kT0));
    s.record("k2", "", 200, 0, kT0);  // refresh k2, then add k5 -> k3 goes
    s.record("k5", "", 300, 0, kT0);
    QVERIFY(!s.lookup("k3", kT0));
    QVERIFY(s.lookup("k2", kT0));
  }

  void ignoresGarbage() {
    ResumeStore s;
    s.parse("not a resume file\n12.0\tkey\n", kT0);
    QCOMPARE(s.size(), std::size_t{0});
    s.parse("chobi-resume 2\nabc\t1\tkey\tp\n\n12.5\n\t\n12.5\tx\tkey\tp\n12.5\t" +
                std::to_string(kT0) + "\tok\t/p\r\n",
            kT0);
    QCOMPARE(s.size(), std::size_t{1});
    QCOMPARE(s.lookup("ok", kT0).value_or(-1), 12.5);
  }
};

QTEST_APPLESS_MAIN(ResumeStoreTest)
#include "test_resume_store.moc"
