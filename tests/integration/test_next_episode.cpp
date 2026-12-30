// SPDX-License-Identifier: GPL-3.0-or-later
// The end of an episode with the real window and the real engine (headless): what mpv reports at
// the end of a file, and in which order, decides whether the next episode starts.
#include <QtTest>

#include <clocale>
#include <cmath>
#include <memory>

#include <QMenu>
#include <QTemporaryDir>
#include <QToolButton>

#include "../ui/FakeMediaControls.h"
#include "../ui/WaitForBackground.h"
#include "app/MainWindow.h"
#include "app/NextEpisodeBar.h"
#include "app/ResumeService.h"
#include "engine/MpvEngine.h"
#include "engine/PipeWire.h"

using chobi::MainWindow;
using chobi::MpvEngine;

class NextEpisodeTest : public QObject {
  Q_OBJECT

  QTemporaryDir dir;
  FakeMediaControls controls;
  std::unique_ptr<MpvEngine> engine;
  std::shared_ptr<chobi::ResumeService> resume;
  std::unique_ptr<MainWindow> window;
  QString first, second;

  bool playing() const {
    const auto& s = engine->state();
    return s.loaded && !s.paused && !s.eofReached && s.position > 0.2;
  }

  // The window names the next video before the engine has let go of the one before.
  void openAndPlay(const QString& path) {
    QSignalSpy loaded(engine.get(), &MpvEngine::fileLoaded);
    window->openLocation(path);
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 8000);
    QTRY_VERIFY_WITH_TIMEOUT(playing(), 5000);
    QCOMPARE(window->currentLocation(), path);
  }

  void seekNearTheEnd() {
    engine->setPaused(false);
    engine->seekAbsolute(engine->state().duration - 0.5, true);
  }

 private slots:
  void initTestCase() {
    std::setlocale(LC_NUMERIC, "C");
    chobi::avoidMissingPipeWire();  // as in main()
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
    QFile::remove(dir.filePath("resume.tsv"));
    resume = std::make_shared<chobi::ResumeService>(dir.filePath("resume.tsv"));
    services.resume = resume;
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
    waitForBackground();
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
    engine->seekAbsolute(length - 2, true);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > length - 1.9, 5000);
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

  // --- The queue
  // ----------------------------------------------------------------------------------

  void theQueuePlaysOnByItself() {
    // One of them can't be played.
    const QString broken = dir.filePath("Broken.mkv");
    QFile f(broken);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QByteArray(100000, 'x'));
    f.close();
    QSignalSpy loaded(engine.get(), &MpvEngine::fileLoaded);
    window->openLocations({second, broken, first});
    QTRY_VERIFY_WITH_TIMEOUT(window->osdText().contains("Broken"), 8000);
    QTRY_VERIFY_WITH_TIMEOUT(window->currentLocation() == first && loaded.size() == 1 && playing(),
                             8000);
    QTRY_VERIFY(engine->state().duration > 0);
    seekNearTheEnd();
    QTRY_VERIFY_WITH_TIMEOUT(
        window->currentLocation() == second && playing() && engine->state().position < 5, 8000);
    QCOMPARE(window->nextEpisodeText(), QString());  // no countdown
    seekNearTheEnd();                                // the last one: that's it
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().eofReached && engine->state().paused, 5000);
    waitForBackground();
    QTest::qWait(300);
    QCOMPARE(window->currentLocation(), second);
    QCOMPARE(window->nextEpisodeText(), QString());
    QTest::keyClick(window.get(), Qt::Key_P);
    QTRY_VERIFY_WITH_TIMEOUT(window->currentLocation() == first && playing(), 8000);
  }

  // --- Subtitle lines with the keys
  // ---------------------------------------------------------------

  void linesByKey() {
    const QString lines = QStringLiteral(CHOBI_FIXTURE_DIR "/lines.mkv");
    if (!QFile::exists(lines)) QSKIP("fixture missing");
    openAndPlay(lines);
    const auto& s = engine->state();
    const auto near = [](double a, double b) { return std::fabs(a - b) < 0.03; };
    QTRY_VERIFY_WITH_TIMEOUT(near(s.lineStart, 1), 5000);
    QTest::keyClick(window.get(), Qt::Key_R);
    QVERIFY(near(s.loopStart, 1) && near(s.loopEnd, 2));
    int rounds = 0;
    double last = s.position;
    auto watch = std::make_unique<QObject>();
    connect(engine.get(), &MpvEngine::positionChanged, watch.get(), [&](double at) {
      if (at < last - 0.4) ++rounds;
      last = at;
    });
    QTRY_VERIFY_WITH_TIMEOUT(rounds >= 2, 8000);
    watch.reset();

    // The repeat goes along to the next line, and back.
    QTest::keyClick(window.get(), Qt::Key_Right, Qt::ShiftModifier);
    QTRY_VERIFY_WITH_TIMEOUT(near(s.loopStart, 3) && near(s.loopEnd, 4), 8000);
    QTRY_VERIFY(s.position > 2.9 && s.position < 4.1);
    QTest::qWait(1300);
    QVERIFY(near(s.loopStart, 3) && s.position > 2.9 && s.position < 4.1);
    QTest::keyClick(window.get(), Qt::Key_Left, Qt::ShiftModifier);
    QTRY_VERIFY_WITH_TIMEOUT(near(s.loopStart, 1) && near(s.loopEnd, 2), 8000);
    QTest::keyClick(window.get(), Qt::Key_R);
    QVERIFY(s.loopStart < 0);
    QTRY_VERIFY_WITH_TIMEOUT(s.position > 2.2, 5000);  // plays on
    // The one just heard, though it is over.
    QTest::keyClick(window.get(), Qt::Key_R);
    QVERIFY2(near(s.loopStart, 1), qPrintable(QString::number(s.loopStart)));
    QTRY_VERIFY_WITH_TIMEOUT(s.position < 2.1, 5000);
  }

  // --- What was set for a video comes back with it
  // -------------------------------------------------

  void choicesComeBack() {
    const QString film = dir.filePath("Film.mkv"), subs = dir.filePath("Film.en.srt");
    const QString clip = QStringLiteral(CHOBI_FIXTURE_DIR "/multi_audio.mkv");
    if (!QFile::exists(clip)) QSKIP("fixture missing");
    QVERIFY(QFile::copy(clip, film));
    QVERIFY(QFile::copy(QStringLiteral(CHOBI_FIXTURE_DIR "/lines.srt"), subs));
    QVERIFY(QFile::copy(subs, dir.filePath("Film.fr.srt")));
    const auto selected = [this](chobi::core::TrackType type) -> std::string {
      for (const auto& t : engine->tracks()) {
        if (t.type == type && t.selected) return std::to_string(t.id) + " " + t.language;
      }
      return "none";
    };
    using chobi::core::TrackType;
    openAndPlay(film);
    QTRY_VERIFY(engine->tracks().size() >= 6);
    std::int64_t french = 0;
    for (const auto& t : engine->tracks()) {
      if (t.type == TrackType::Subtitle && t.language == "fr") french = t.id;
    }
    QVERIFY(french > 0);
    QTest::keyClick(window.get(), Qt::Key_A);
    QTest::keyClick(window.get(), Qt::Key_A);
    for (QToolButton* b : window->findChildren<QToolButton*>()) {
      if (b->toolTip() == "Subtitles (S)") QTest::mousePress(b, Qt::LeftButton);
    }
    auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
    QVERIFY(menu);
    for (QAction* a : menu->actions()) {
      if (a->text().contains("French")) a->trigger();
    }
    menu->close();
    QTRY_COMPARE(selected(TrackType::Audio), std::string("3 "));
    QTRY_VERIFY(selected(TrackType::Subtitle) == std::to_string(french) + " fr");
    engine->setSubtitleDelay(0.4);
    engine->setRotation(90);
    engine->setBrightness(15);

    openAndPlay(first);
    QCOMPARE(engine->state().rotation, 0);
    QCOMPARE(engine->state().subtitleDelay, 0.0);
    waitForBackground();

    openAndPlay(film);
    QTRY_COMPARE(selected(TrackType::Audio), std::string("3 "));
    QTRY_VERIFY(selected(TrackType::Subtitle).find("fr") != std::string::npos);
    QCOMPARE(engine->state().subtitleDelay, 0.4);
    QCOMPARE(engine->state().rotation, 90);
    QCOMPARE(engine->state().brightness, 15);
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
