// SPDX-License-Identifier: GPL-3.0-or-later
// Media keys and the desktop's media controls with the real MainWindow (offscreen), a fake engine
// and a fake desktop: what is shown, what the buttons do, and that no key press counts twice.
#include <QtTest>

#include <memory>

#include <QTemporaryDir>

#include "FakeEngine.h"
#include "FakeMediaControls.h"
#include "WaitForBackground.h"
#include "app/MainWindow.h"

using chobi::MainWindow;
using chobi::core::Action;
using chobi::core::NowPlaying;
using Status = chobi::core::NowPlaying::Status;

class MediaSessionTest : public QObject {
  Q_OBJECT

  QTemporaryDir dir;
  std::unique_ptr<FakeEngine> engine;
  std::unique_ptr<FakeMediaControls> controls;
  std::unique_ptr<MainWindow> window;
  QStringList videos;

  void openAndLoad(const QString& location, double duration = 100) {
    QSignalSpy probed(window.get(), &MainWindow::probeFinished);
    window->openLocation(location);
    QTRY_COMPARE(probed.size(), 1);
    engine->s.mediaTitle.clear();
    engine->s.paused = false;
    engine->s.eofReached = false;
    engine->finishLoading(duration);
    QTRY_VERIFY(controls->now().duration == duration);
  }

  void playToTheEnd() {
    engine->s.position = engine->s.duration;
    emit engine->positionChanged(engine->s.position);
    engine->s.eofReached = true;
    emit engine->eofReachedChanged(true);
    engine->setPaused(true);
  }

  QString lastOpened() const { return QString::fromStdString(engine->opened.back().location); }

  void press(Action action) { emit controls->triggered(action); }

  // QTest::keyClick() aborts on media keys with Qt 6.8.
  void keyDown(int key) {
    QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(window.get(), &event);
  }
  void keyUp(int key) {
    QKeyEvent event(QEvent::KeyRelease, key, Qt::NoModifier);
    QApplication::sendEvent(window.get(), &event);
  }
  void keyClick(int key) {
    keyDown(key);
    keyUp(key);
  }

 private slots:
  void initTestCase() {
    for (const char* name : {"Show S01E01.mkv", "Show S01E02.mkv", "Show S01E03.mkv"}) {
      videos << dir.filePath(name);
      QFile f(videos.back());
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("x");
    }
  }

  void init() {
    engine = std::make_unique<FakeEngine>();
    controls = std::make_unique<FakeMediaControls>();
    MainWindow::Services services;
    services.mediaControls = controls.get();
    window = std::make_unique<MainWindow>(engine.get(), new QWidget, services);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
  }

  void cleanup() {
    window.reset();
    controls.reset();
    engine.reset();
  }

  void nothingToShowBeforeTheFirstVideo() {
    engine->setVolume(100);
    QTest::qWait(50);
    QVERIFY(controls->now().status == Status::Stopped);
    for (Action a : {Action::Play, Action::Pause, Action::TogglePause, Action::Stop,
                     Action::NextFile, Action::PreviousFile}) {
      press(a);
    }
    emit controls->seekToRequested(5);
    emit controls->seekByRequested(5);
    QVERIFY(engine->seeks.empty());
    QVERIFY(engine->opened.empty());
    QCOMPARE(window->osdText(), QString());
  }

  void followsTheEngine() {
    openAndLoad(videos[0]);
    QVERIFY(controls->now().status == Status::Playing);
    QCOMPARE(controls->now().title, std::string("Show S01E01.mkv"));
    QVERIFY(controls->now().hasNeighbours);

    engine->s.mediaTitle = "<b>A & B</b>";  // plain data, passed on as it is
    emit engine->mediaTitleChanged("<b>A & B</b>");
    QTRY_COMPARE(controls->now().title, std::string("<b>A & B</b>"));

    engine->setPaused(true);
    QTRY_VERIFY(controls->now().status == Status::Paused);
    engine->setPaused(false);
    QTRY_VERIFY(controls->now().status == Status::Playing);
    engine->setSpeed(1.5);
    QTRY_COMPARE(controls->now().speed, 1.5);
    engine->setVolume(40);
    QTRY_COMPARE(controls->now().volume, 40.0);
    playToTheEnd();
    QTRY_VERIFY(controls->now().status == Status::Paused);

    engine->s.loaded = false;  // as MpvEngine reports a broken file
    emit engine->fileEnded();
    emit engine->fileFailed("broken");
    QTRY_VERIFY(controls->now().status == Status::Stopped);
    QVERIFY(controls->now().title.empty());
  }

  void tellsChangesOnly() {
    openAndLoad(videos[0]);
    engine->setPaused(true);
    QTRY_VERIFY(controls->now().status == Status::Paused);
    QTest::qWait(50);
    const std::size_t shown = controls->shown.size();
    controls->jumps.clear();
    for (int i = 0; i < 20; ++i) {
      emit engine->positionChanged(i * 0.04);
      emit engine->pausedChanged(true);
      emit engine->durationChanged(100);
      emit engine->volumeChanged(100);
    }
    engine->setPaused(false);  // and back before anybody could see it
    engine->setPaused(true);
    QTest::qWait(50);
    QCOMPARE(controls->shown.size(), shown);
    QVERIFY(controls->jumps.empty());
    QCOMPARE(controls->position, 19 * 0.04);

    engine->seekAbsolute(50, true);
    QCOMPARE(controls->jumps, std::vector<double>{50});
  }

  void theNextVideoFollowsWithoutAGap() {
    openAndLoad(videos[0]);
    engine->s.mediaTitle = "First";
    emit engine->mediaTitleChanged("First");
    engine->s.position = 90;
    emit engine->positionChanged(90);
    QTRY_COMPARE(controls->now().title, std::string("First"));
    const auto id = controls->now().id;
    controls->shown.clear();

    QSignalSpy probed(window.get(), &MainWindow::probeFinished);
    window->openLocation(videos[1]);
    QVERIFY(window->windowTitle().startsWith("Show S01E02.mkv"));  // not still "First"
    QTRY_COMPARE(controls->now().title, std::string("Show S01E02.mkv"));
    QVERIFY(controls->now().id != id);
    QCOMPARE(controls->position, 0.0);
    emit engine->positionChanged(91);  // the first one plays on until the second is found
    QCOMPARE(controls->position, 0.0);
    QTRY_COMPARE(probed.size(), 1);
    engine->s.loaded = false;
    emit engine->fileEnded();
    emit engine->fileStarted();
    QTest::qWait(50);
    engine->s.mediaTitle.clear();
    engine->finishLoading(200);
    QTRY_COMPARE(controls->now().duration, 200.0);
    for (const NowPlaying& now : controls->shown) QVERIFY(now.status == Status::Playing);
  }

  void playPauseAndStop() {
    openAndLoad(videos[0]);
    press(Action::Play);  // already does
    QVERIFY(!engine->s.paused);
    press(Action::Pause);
    QVERIFY(engine->s.paused);
    press(Action::Pause);
    QVERIFY(engine->s.paused);
    press(Action::Play);
    QVERIFY(!engine->s.paused);
    press(Action::TogglePause);
    QVERIFY(engine->s.paused);
    press(Action::TogglePause);
    QVERIFY(!engine->s.paused);

    engine->s.position = 50;
    press(Action::Stop);
    QVERIFY(engine->s.paused);
    QVERIFY(engine->s.loaded);
    QCOMPARE(engine->seeks, std::vector<double>{0});
    QTRY_VERIFY(controls->now().status == Status::Paused);
  }

  void playAtTheEndStartsOver() {
    openAndLoad(videos[2]);
    playToTheEnd();
    press(Action::Play);
    QCOMPARE(engine->seeks, std::vector<double>{0});
    QVERIFY(!engine->s.paused);
  }

  void pauseAndStopEndTheCountdown_data() {
    QTest::addColumn<int>("key");
    QTest::newRow("pause button") << 0;
    QTest::newRow("stop button") << 1;
    QTest::newRow("seek on the desktop's bar") << 2;
    QTest::newRow("pause key") << int(Qt::Key_MediaPause);
    QTest::newRow("stop key") << int(Qt::Key_MediaStop);
  }

  void pauseAndStopEndTheCountdown() {
    QFETCH(int, key);
    openAndLoad(videos[0]);
    playToTheEnd();
    QTRY_VERIFY(!window->nextEpisodeText().isEmpty());
    switch (key) {
      case 0: press(Action::Pause); break;
      case 1: press(Action::Stop); break;
      case 2: emit controls->seekToRequested(40); break;
      default: keyClick(key);
    }
    waitForBackground();
    QTest::qWait(50);
    QCOMPARE(window->nextEpisodeText(), QString());
    QCOMPARE(engine->opened.size(), std::size_t{1});
  }

  void nextAndPrevious() {
    openAndLoad(videos[1]);
    press(Action::NextFile);
    QTRY_COMPARE(lastOpened(), videos[2]);
    engine->finishLoading(100);
    press(Action::PreviousFile);
    QTRY_COMPARE(lastOpened(), videos[1]);
  }

  void nextLeavesABrokenFileBehind() {
    openAndLoad(videos[0]);
    engine->s.loaded = false;
    emit engine->fileEnded();
    emit engine->fileFailed("broken");
    QTRY_VERIFY(controls->now().status == Status::Stopped);
    QVERIFY(controls->now().hasNeighbours);
    press(Action::NextFile);
    QTRY_COMPARE(lastOpened(), videos[1]);
  }

  void streamsHaveNoNeighbours() {
    openAndLoad("https://example.com/live/film.mkv");
    QVERIFY(!controls->now().hasNeighbours);
    press(Action::NextFile);
    press(Action::PreviousFile);
    QTest::qWait(50);
    QCOMPARE(engine->opened.size(), std::size_t{1});
    QCOMPARE(window->osdText(), QString());
  }

  void streamAddressesStayPrivate_data() {
    QTest::addColumn<QString>("address");
    QTest::addColumn<QString>("title");  // what mpv makes of it
    QTest::addColumn<QString>("shown");
    QTest::newRow("no title") << "https://me:secret@example.com/a%20b/film.mkv?token=secret" << ""
                              << "film.mkv";
    QTest::newRow("end of the address") << "https://example.com/my%20film.mkv?token=secret"
                                        << "my film.mkv?token=secret" << "my film.mkv";
    QTest::newRow("no file name") << "https://example.com/?key=secret" << "?key=secret"
                                  << "example.com";
    QTest::newRow("key at the end") << "rtmp://example.com/live/secret" << "secret" << "example.com";
    QTest::newRow("playlist") << "https://example.com/list.m3u" << "film.mkv?token=secret"
                              << "film.mkv";
    QTest::newRow("playlist, no name") << "https://example.com/list.m3u" << "?token=secret"
                                       << "example.com";
    QTest::newRow("local playlist") << dir.filePath("list.m3u") << "film.mkv?token=secret"
                                    << "film.mkv";
    QTest::newRow("question") << "https://example.com/film.mkv" << "Who? Me?" << "Who? Me?";
    QTest::newRow("real title") << "https://example.com/film.mkv?token=secret" << "Real Title"
                                << "Real Title";
  }

  void streamAddressesStayPrivate() {
    QFETCH(QString, address);
    QFETCH(QString, title);
    QFETCH(QString, shown);
    if (!address.contains("://")) {
      QFile f(address);
      QVERIFY(f.open(QIODevice::WriteOnly));
    }
    openAndLoad(address);
    engine->s.mediaTitle = title.toStdString();
    emit engine->mediaTitleChanged(title);
    QTRY_COMPARE(controls->now().title, shown.toStdString());
    for (const NowPlaying& now : controls->shown) {
      QVERIFY(now.title.find("secret") == std::string::npos);
    }
  }

  void seekVolumeSpeedAndOpen() {
    openAndLoad(videos[0]);
    emit controls->seekToRequested(30);
    QCOMPARE(engine->seeks.back(), 30.0);
    emit engine->playbackRestarted();
    emit controls->seekByRequested(-10);
    QCOMPARE(engine->seeks.back(), 20.0);
    emit engine->playbackRestarted();
    emit controls->seekByRequested(1000);
    QCOMPARE(engine->seeks.back(), 100.0);
    emit controls->volumeRequested(35);
    QCOMPARE(engine->s.volume, 35.0);
    emit controls->speedRequested(1.25);
    QCOMPARE(engine->s.speed, 1.25);
    emit controls->openRequested(videos[2]);
    QTRY_COMPARE(lastOpened(), videos[2]);
  }

  void raiseBringsTheWindowBack() {
    window->minimize();
    QTRY_VERIFY(window->isMinimized());
    emit controls->raiseRequested();
    QTRY_VERIFY(!window->isMinimized());
    QCOMPARE(window->currentLocation(), QString());
  }

  // The focused window gets the key and, on Windows, so do the media controls.
  void aKeyPressCountsOnce_data() {
    QTest::addColumn<int>("key");
    QTest::newRow("play") << int(Qt::Key_MediaPlay);
    QTest::newRow("play/pause") << int(Qt::Key_MediaTogglePlayPause);
  }

  void aKeyPressCountsOnce() {
    QFETCH(int, key);
    openAndLoad(videos[0]);
    // Nobody else takes the keys: the window does. Holding one down doesn't flicker.
    keyDown(key);
    QVERIFY(engine->s.paused);
    QKeyEvent held(QEvent::KeyPress, key, Qt::NoModifier, QString(), true);
    QApplication::sendEvent(window.get(), &held);
    QVERIFY(engine->s.paused);
    keyUp(key);
    keyClick(key);
    QVERIFY(!engine->s.paused);

    controls->keys = true;
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(window.get(), &press);
    QVERIFY(!press.isAccepted());  // left to the system
    QVERIFY(!engine->s.paused);
    this->press(Action::Pause);  // which sends it here
    QVERIFY(engine->s.paused);
    QTest::keyClick(window.get(), Qt::Key_Space);  // other keys are still the window's
    QVERIFY(!engine->s.paused);
  }

  void keysInTheWindow() {
    openAndLoad(videos[1]);
    keyClick(Qt::Key_MediaPause);
    QVERIFY(engine->s.paused);
    keyClick(Qt::Key_MediaPause);
    QVERIFY(engine->s.paused);
    engine->setPaused(false);
    keyClick(Qt::Key_MediaStop);
    QVERIFY(engine->s.paused);
    QCOMPARE(engine->seeks, std::vector<double>{0});
    keyClick(Qt::Key_MediaNext);
    QTRY_COMPARE(lastOpened(), videos[2]);
    engine->finishLoading(100);
    keyClick(Qt::Key_MediaPrevious);
    QTRY_COMPARE(lastOpened(), videos[1]);
  }

  void keysWorkWithoutAService() {
    window = std::make_unique<MainWindow>(engine.get(), new QWidget, MainWindow::Services{});
    window->show();
    QSignalSpy probed(window.get(), &MainWindow::probeFinished);
    window->openLocation(videos[0]);
    QTRY_COMPARE(probed.size(), 1);
    engine->finishLoading(100);
    keyClick(Qt::Key_MediaPlay);
    QVERIFY(engine->s.paused);
  }

  void quitAndGone() {
    openAndLoad(videos[0]);
    press(Action::Quit);
    QVERIFY(!window->isVisible());
    window.reset();
    QVERIFY(controls->now().status == Status::Stopped);
    press(Action::NextFile);  // a late one finds nobody
  }
};

QTEST_MAIN(MediaSessionTest)
#include "test_media_session.moc"
