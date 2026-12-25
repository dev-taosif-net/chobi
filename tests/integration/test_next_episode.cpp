// SPDX-License-Identifier: GPL-3.0-or-later
// The end of an episode with the real window and the real engine (headless): what mpv reports at
// the end of a file, and in which order, decides whether the next episode starts.
#include <QtTest>

#include <clocale>
#include <cmath>
#include <memory>

#include <QTemporaryDir>

#include "../ui/WaitForBackground.h"
#include "app/MainWindow.h"
#include "app/NextEpisodeBar.h"
#include "engine/MpvEngine.h"

using chobi::MainWindow;
using chobi::MpvEngine;

class NextEpisodeTest : public QObject {
  Q_OBJECT

  QTemporaryDir dir;
  std::unique_ptr<MpvEngine> engine;
  std::unique_ptr<MainWindow> window;
  QString first, second;

  bool playing() const {
    const auto& s = engine->state();
    return s.loaded && !s.paused && !s.eofReached && s.position > 0.2;
  }

  void seekNearTheEnd() {
    engine->setPaused(false);
    engine->seekAbsolute(engine->state().duration - 0.5, true);
  }

 private slots:
  void initTestCase() {
    std::setlocale(LC_NUMERIC, "C");
    const QString clip = QStringLiteral(CHOBI_FIXTURE_DIR "/h264_aac.mp4");
    if (!QFile::exists(clip)) QSKIP("fixture missing");
    first = dir.filePath("Show S01E01.mp4");
    second = dir.filePath("Show S01E02.mp4");
    QVERIFY(QFile::copy(clip, first));
    QVERIFY(QFile::copy(clip, second));
  }

  void init() {
    MpvEngine::Options o;
    o.headless = true;
    engine = std::make_unique<MpvEngine>(o);
    QVERIFY2(engine->isValid(), qPrintable(engine->initError()));
    window = std::make_unique<MainWindow>(engine.get(), new QWidget, MainWindow::Services{});
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    window->openLocation(first);
    QTRY_VERIFY_WITH_TIMEOUT(playing() && engine->state().duration > 0, 5000);
  }

  void cleanup() {
    window.reset();
    engine.reset();
  }

  void playsOnAfterTheCountdown() {
    seekNearTheEnd();
    QTRY_COMPARE_WITH_TIMEOUT(window->nextEpisodeText(), QStringLiteral("Next: Show S01E02"), 5000);
    QVERIFY(engine->state().eofReached);
    QCOMPARE(window->currentLocation(), first);
    QSignalSpy loaded(engine.get(), &MpvEngine::fileLoaded);
    QTRY_COMPARE_WITH_TIMEOUT(window->currentLocation(), second, 8000);
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(playing() && engine->state().position < 5, 5000);
    // The last one ends like any other video.
    seekNearTheEnd();
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().eofReached, 5000);
    waitForBackground();
    QTest::qWait(300);
    QCOMPARE(window->nextEpisodeText(), QString());
  }

  void spaceReplaysAndLeftGoesBack() {
    seekNearTheEnd();
    QTRY_VERIFY_WITH_TIMEOUT(!window->nextEpisodeText().isEmpty(), 5000);
    QTest::keyClick(window.get(), Qt::Key_Space);
    QCOMPARE(window->nextEpisodeText(), QString());
    QTRY_VERIFY_WITH_TIMEOUT(playing() && engine->state().position < 5, 5000);

    seekNearTheEnd();  // reaching the end once more offers it once more
    QTRY_VERIFY_WITH_TIMEOUT(!window->nextEpisodeText().isEmpty(), 5000);
    QTest::keyClick(window.get(), Qt::Key_Left);
    QCOMPARE(window->nextEpisodeText(), QString());
    QTRY_VERIFY_WITH_TIMEOUT(!engine->state().eofReached, 5000);
    QTest::qWait(chobi::NextEpisodeBar::kSeconds * 1000 + 500);
    QCOMPARE(window->currentLocation(), first);
  }

  void aRepeatedSectionAtTheEndNeverEndsTheVideo() {
    const double length = engine->state().duration;
    engine->seekAbsolute(length - 1.5, true);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > length - 1.4, 5000);
    QTest::keyClick(window.get(), Qt::Key_L);
    QTRY_VERIFY_WITH_TIMEOUT(!window->nextEpisodeText().isEmpty(), 5000);  // only half set: ends
    QTest::keyClick(window.get(), Qt::Key_L);
    QCOMPARE(window->nextEpisodeText(), QString());
    const double start = engine->state().loopStart;
    QCOMPARE(engine->state().loopEnd, length);

    QTRY_VERIFY_WITH_TIMEOUT(!engine->state().eofReached && !engine->state().paused, 5000);
    int rounds = 0;
    double last = 0;
    bool ended = false;
    auto watch = std::make_unique<QObject>();
    connect(engine.get(), &MpvEngine::positionChanged, watch.get(), [&](double s) {
      if (s < last - 0.5) ++rounds;
      last = s;
      QVERIFY(s > start - 0.1);
    });
    connect(engine.get(), &MpvEngine::eofReachedChanged, watch.get(), [&](bool e) { ended |= e; });
    QTRY_VERIFY_WITH_TIMEOUT(rounds >= 3, 15000);
    engine->seekAbsolute(length, true);  // the far end of the seek bar is in the section too
    QTRY_VERIFY_WITH_TIMEOUT(rounds >= 5, 15000);
    QVERIFY(!ended);
    QCOMPARE(window->nextEpisodeText(), QString());
    QCOMPARE(window->currentLocation(), first);

    watch.reset();
    QTest::keyClick(window.get(), Qt::Key_L);  // off: now it ends as always
    QTRY_VERIFY_WITH_TIMEOUT(!window->nextEpisodeText().isEmpty(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(window->currentLocation(), second, 8000);
    QVERIFY(engine->state().loopStart < 0);
  }

  void chapterKeysReachEveryChapter() {
    const QString film = QStringLiteral(CHOBI_FIXTURE_DIR "/chapters.mkv");
    if (!QFile::exists(film)) QSKIP("fixture missing");
    window->openLocation(film);
    QTRY_COMPARE_WITH_TIMEOUT(engine->chapters().size(), std::size_t{4}, 5000);
    engine->setPaused(true);
    engine->seekAbsolute(0, true);
    const auto press = [&](Qt::Key key, int times, double expected) {
      QSignalSpy restarted(engine.get(), &MpvEngine::playbackRestarted);
      for (int i = 0; i < times; ++i) QTest::keyClick(window.get(), key, Qt::ControlModifier);
      return QTest::qWaitFor([&] {
        return !restarted.isEmpty() && std::fabs(engine->state().position - expected) < 0.06;
      }, 5000);
    };
    // One by one, each from where mpv really landed, then faster than mpv can seek.
    for (double start : {3.0, 6.5, 9.0}) QVERIFY(press(Qt::Key_Right, 1, start));
    for (double start : {6.5, 3.0, 0.0}) QVERIFY(press(Qt::Key_Left, 1, start));
    QVERIFY(press(Qt::Key_Right, 2, 6.5));
    QCOMPARE(window->osdText(), QStringLiteral("Chapter 3"));
    QVERIFY(press(Qt::Key_Left, 2, 0.0));
    QCOMPARE(window->osdText(), QStringLiteral("Intro"));
  }

  void nextKeyWorksMidway() {
    QSignalSpy loaded(engine.get(), &MpvEngine::fileLoaded);
    QTest::keyClick(window.get(), Qt::Key_N);
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 5000);
    QCOMPARE(window->currentLocation(), second);
    QTRY_VERIFY_WITH_TIMEOUT(playing(), 5000);
    QTest::keyClick(window.get(), Qt::Key_N);
    QTRY_VERIFY_WITH_TIMEOUT(window->osdText().startsWith("No next video"), 5000);
    QVERIFY(playing());
  }
};

QTEST_MAIN(NextEpisodeTest)
#include "test_next_episode.moc"
