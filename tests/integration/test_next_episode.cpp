// SPDX-License-Identifier: GPL-3.0-or-later
// The end of an episode with the real window and the real engine (headless): what mpv reports at
// the end of a file, and in which order, decides whether the next episode starts.
#include <QtTest>

#include <clocale>
#include <cmath>
#include <memory>

#include <QTemporaryDir>

#include "../ui/FakeMediaControls.h"
#include "../ui/WaitForBackground.h"
#include "app/MainWindow.h"
#include "app/NextEpisodeBar.h"
#include "engine/MpvEngine.h"

using chobi::MainWindow;
using chobi::MpvEngine;

class NextEpisodeTest : public QObject {
  Q_OBJECT

  QTemporaryDir dir;
  FakeMediaControls controls;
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
    MainWindow::Services services;
    services.mediaControls = &controls;
    controls.shown.clear();
    controls.jumps.clear();
    window = std::make_unique<MainWindow>(engine.get(), new QWidget, services);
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

  void mediaControlsFollow() {
    using chobi::core::Action;
    using Status = chobi::core::NowPlaying::Status;
    QTRY_VERIFY_WITH_TIMEOUT(controls.now().duration > 11, 5000);
    QVERIFY(controls.now().status == Status::Playing);
    QCOMPARE(controls.now().title, std::string("Show S01E01.mp4"));

    // While it just plays there is nothing to report. A busy machine may stall playback, which is
    // worth a report, so only the usual case is checked: far fewer than one for every position.
    controls.jumps.clear();
    const std::size_t shown = controls.shown.size();
    const double from = engine->state().position;
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > from + 1.5, 20000);
    QVERIFY(controls.jumps.size() <= 2);
    QCOMPARE(controls.shown.size(), shown);

    emit controls.triggered(Action::Pause);
    QTRY_VERIFY_WITH_TIMEOUT(controls.now().status == Status::Paused, 5000);
    controls.jumps.clear();
    emit controls.seekToRequested(8);
    QTRY_VERIFY_WITH_TIMEOUT(!controls.jumps.empty() && std::fabs(controls.jumps.back() - 8) < 0.2,
                             5000);
    emit controls.triggered(Action::Stop);
    QTRY_VERIFY_WITH_TIMEOUT(controls.position < 0.1, 5000);
    QVERIFY(controls.now().status == Status::Paused);

    // At the end: paused there, and Play starts over.
    emit controls.triggered(Action::Play);
    QTRY_VERIFY_WITH_TIMEOUT(playing(), 5000);
    seekNearTheEnd();
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().eofReached && engine->state().paused, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(controls.now().status == Status::Paused, 5000);
    emit controls.triggered(Action::Play);
    QCOMPARE(window->nextEpisodeText(), QString());
    QTRY_VERIFY_WITH_TIMEOUT(playing() && engine->state().position < 5, 5000);

    // Never "nothing open" between two videos.
    controls.shown.clear();
    emit controls.triggered(Action::NextFile);
    QTRY_VERIFY_WITH_TIMEOUT(controls.now().title == "Show S01E02.mp4" &&
                                 controls.now().duration > 11, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(playing(), 5000);
    for (const auto& now : controls.shown) QVERIFY(now.status != Status::Stopped);
  }
};

QTEST_MAIN(NextEpisodeTest)
#include "test_next_episode.moc"
