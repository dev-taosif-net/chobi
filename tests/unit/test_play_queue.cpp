// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <optional>

#include <QtTest>

#include "core/PlayQueue.h"

using chobi::core::naturalPathLess;
using chobi::core::PlayQueue;
using Items = std::vector<std::string>;
using Place = std::optional<std::size_t>;

class PlayQueueTest : public QObject {
  Q_OBJECT

  static PlayQueue abcd(Place current) {
    PlayQueue q;
    q.set({"a", "b", "c", "d"}, current);
    return q;
  }

 private slots:
  void emptyQueueDoesNothing() {
    PlayQueue q;
    QVERIFY(q.empty());
    QVERIFY(!q.current());
    QVERIFY(!q.neighbour(1, false));
    QVERIFY(!q.neighbour(-1, true));
    q.remove(0);
    q.move(0, 1);
    q.setCurrent(0);
    q.sort();
    q.shuffle([](std::size_t) { return std::size_t{0}; });
    QVERIFY(q.empty());
    QVERIFY(!q.current());
  }

  void neighbours() {
    PlayQueue q = abcd(1);
    QCOMPARE(q.neighbour(1, false), Place(2));
    QCOMPARE(q.neighbour(-1, false), Place(0));
    QVERIFY(!q.neighbour(0, true));
    QVERIFY(!q.neighbour(-2, false));
    q.setCurrent(3);
    QVERIFY(!q.neighbour(1, false));
    QCOMPARE(q.neighbour(1, true), Place(0));
    QCOMPARE(q.neighbour(-7, true), Place(0));
    q.setCurrent(9);  // there is none
    QCOMPARE(q.current(), Place(3));
    q.set({"only"}, 0);
    QCOMPARE(q.neighbour(1, true), Place(0));
    QVERIFY(!q.neighbour(1, false));
  }

  void aCurrentVideoOutOfRangeIsNone() { QVERIFY(!abcd(4).current()); }

  void beforeTheFirstOnePlays() {
    const PlayQueue q = abcd(std::nullopt);
    QCOMPARE(q.neighbour(1, false), Place(0));
    QVERIFY(!q.neighbour(-1, false));
  }

  void removingOthersKeepsTheCurrentOne() {
    PlayQueue q = abcd(2);
    q.remove(0);
    QCOMPARE(q.current(), Place(1));
    q.remove(2);  // d
    QCOMPARE(q.current(), Place(1));
    QCOMPARE(q.items(), Items({"b", "c"}));
    q.remove(5);
    QCOMPARE(q.size(), std::size_t{2});
  }

  // It goes on where the video that plays had been.
  void removingTheCurrentOne() {
    PlayQueue q = abcd(1);
    q.remove(1);
    QVERIFY(!q.current());
    QCOMPARE(q.neighbour(1, false), Place(1));   // c
    QCOMPARE(q.neighbour(-1, false), Place(0));  // a
    q.remove(0);
    QCOMPARE(q.neighbour(1, false), Place(0));  // still c
    QVERIFY(!q.neighbour(-1, false));

    q = abcd(3);
    q.remove(3);
    QVERIFY(!q.neighbour(1, false));
    QCOMPARE(q.neighbour(1, true), Place(0));
    q.append({"e"});
    QCOMPARE(q.neighbour(1, false), Place(3));
  }

  void movingFollowsTheCurrentOne_data() {
    QTest::addColumn<int>("from");
    QTest::addColumn<int>("to");
    QTest::addColumn<QString>("order");
    QTest::newRow("the current one down") << 1 << 3 << "acdb";
    QTest::newRow("the current one up") << 1 << 0 << "bacd";
    QTest::newRow("past it, down") << 0 << 2 << "bcad";
    QTest::newRow("past it, up") << 3 << 0 << "dabc";
    QTest::newRow("onto it") << 2 << 1 << "acbd";
    QTest::newRow("elsewhere") << 2 << 3 << "abdc";
    QTest::newRow("nowhere") << 1 << 1 << "abcd";
    QTest::newRow("too far") << 1 << 4 << "abcd";
    QTest::newRow("from too far") << 4 << 1 << "abcd";
  }
  void movingFollowsTheCurrentOne() {
    QFETCH(int, from);
    QFETCH(int, to);
    PlayQueue q = abcd(1);
    q.move(static_cast<std::size_t>(from), static_cast<std::size_t>(to));
    QString order;
    for (const std::string& s : q.items()) order += QString::fromStdString(s);
    QTEST(order, "order");
    QCOMPARE(q.items()[*q.current()], std::string("b"));
  }

  void sortsLikePeopleDo() {
    PlayQueue q;
    q.set({"/v/B/1.mkv", "/v/A/Ep 10.mkv", "/v/A/Ep 2.mkv", "/v/z.mkv"}, 1);
    q.sort();
    QCOMPARE(q.items(), Items({"/v/z.mkv", "/v/A/Ep 2.mkv", "/v/A/Ep 10.mkv", "/v/B/1.mkv"}));
    QCOMPARE(q.current(), Place(2));
    QVERIFY(!naturalPathLess("/v/a.mkv", "/v/a.mkv"));
    QVERIFY(naturalPathLess("/v/Season 2/1.mkv", "/v/Season 10/1.mkv"));
  }

  void theSameVideoTwiceIsFine() {
    PlayQueue q;
    q.set({"b", "a", "b"}, 2);
    q.sort();
    QCOMPARE(q.items(), Items({"a", "b", "b"}));
    QCOMPARE(q.current(), Place(2));
  }

  void shuffleKeepsEveryVideoAndStartsWithTheCurrentOne() {
    for (std::size_t seed = 0; seed < 50; ++seed) {
      PlayQueue q = abcd(2);
      std::size_t n = seed;
      q.shuffle([&n](std::size_t size) { return (n = n * 31 + 7) % size; });
      QCOMPARE(q.current(), Place(0));
      QCOMPARE(q.items().front(), std::string("c"));
      Items sorted = q.items();
      std::sort(sorted.begin(), sorted.end());
      QCOMPARE(sorted, Items({"a", "b", "c", "d"}));
    }
    PlayQueue q = abcd(std::nullopt);
    q.shuffle([](std::size_t) { return std::size_t{0}; });
    QVERIFY(!q.current());
    QVERIFY(q.items() != Items({"a", "b", "c", "d"}));
    q.shuffle([](std::size_t size) { return size + 100; });  // a bad source of chance
    QCOMPARE(q.size(), std::size_t{4});
  }

  void capacity() {
    PlayQueue q;
    q.set(Items(PlayQueue::kCapacity - 1, "x"), 0);
    q.append({"y", "z"});
    QCOMPARE(q.size(), PlayQueue::kCapacity);
    QCOMPARE(q.items().back(), std::string("y"));
    q.append({"z"});
    QCOMPARE(q.size(), PlayQueue::kCapacity);
    q.set(Items(PlayQueue::kCapacity + 5, "x"), PlayQueue::kCapacity);
    QCOMPARE(q.size(), PlayQueue::kCapacity);
    QVERIFY(!q.current());
    q.clear();
    QVERIFY(q.empty());
  }
};

QTEST_APPLESS_MAIN(PlayQueueTest)
#include "test_play_queue.moc"
