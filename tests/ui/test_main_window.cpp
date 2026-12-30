// SPDX-License-Identifier: GPL-3.0-or-later
// Drives the real MainWindow (offscreen) with a fake engine: keyboard shortcuts, Backspace order,
// drag-and-drop with awkward paths, external subtitle discovery, error display, and the
// "resume where stopped" / "remember volume" settings.
#include <atomic>

#include <QtTest>

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QToolButton>

#include "FakeEngine.h"
#include "WaitForBackground.h"
#include "app/ControlsBar.h"
#include "app/MainWindow.h"
#include "app/NextEpisodeBar.h"
#include "app/ResumeService.h"
#include "app/Screenshots.h"
#include "app/SeekHint.h"
#include "app/SeekSlider.h"
#include "app/Settings.h"
#include "app/SettingsDialog.h"
#include "app/WakeLock.h"
#include "core/MiniPlayer.h"
#include "core/ResumeStore.h"
#include "core/TimeFormat.h"

using chobi::AppSettings;
using chobi::MainWindow;
using chobi::ResumeService;
using chobi::SettingsStore;

namespace {

void touch(const QString& path) {
  QFile f(path);
  QVERIFY(f.open(QIODevice::WriteOnly));
  f.write("x");
}

void drop(QWidget* target, const QList<QUrl>& urls) {
  auto* mime = new QMimeData;
  mime->setUrls(urls);
  const QPointF pos(target->width() / 2.0, target->height() / 2.0);
  QDragEnterEvent enter(pos.toPoint(), Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(target, &enter);
  QDropEvent dropEvent(pos, Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(target, &dropEvent);
  delete mime;
}

struct FakeWakeLock final : chobi::WakeLock {
  chobi::core::Awake held = chobi::core::Awake::No;
  void hold(chobi::core::Awake what) override { held = what; }
};

}  // namespace

class MainWindowTest : public QObject {
  Q_OBJECT

  FakeEngine* engine = nullptr;
  MainWindow* window = nullptr;
  QTemporaryDir dir;
  std::shared_ptr<ResumeService> resume;
  std::shared_ptr<SettingsStore> store;

  void createWindow(const AppSettings& settings) {
    delete window;
    resume = std::make_shared<ResumeService>(dir.filePath("resume.tsv"));
    store = std::make_shared<SettingsStore>(dir.filePath("settings.ini"));
    window = new MainWindow(engine, new QWidget, {resume, store, settings, {"bn", "en"}});
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
  }

  // touch() writes 1 byte, so the resume key is "1:<name>"; pre-seed a position for it.
  static std::string keyFor(const QString& fileName) {
    return chobi::core::ResumeStore::makeKey(fileName.toStdString(), 1);
  }
  void seedPosition(const QString& fileName, double seconds) {
    resume->record(keyFor(fileName), dir.filePath(fileName), seconds, 0);
  }

  // Opens `path`, waits for the background probe and fakes a successful load.
  void openAndLoad(const QString& path, double duration = 100) {
    QSignalSpy probed(window, &MainWindow::probeFinished);
    window->openLocation(path);
    QVERIFY(probed.wait(5000));
    QVERIFY(!engine->opened.empty());
    engine->finishLoading(duration);
  }

  // A folder with these videos; returns their paths.
  QStringList makeFolder(const QString& folder, const QStringList& names) {
    QDir(dir.path()).mkpath(folder);
    QStringList paths;
    for (const QString& n : names) {
      paths << dir.filePath(folder + '/' + n);
      touch(paths.back());
    }
    return paths;
  }

  QString lastOpened() const { return QString::fromStdString(engine->opened.back().location); }

  // Playback reaches the end, as mpv reports it with keep-open.
  void playToTheEnd() {
    engine->s.position = engine->s.duration;
    emit engine->positionChanged(engine->s.position);
    engine->setPaused(true);
    engine->s.eofReached = true;
    emit engine->eofReachedChanged(true);
  }

  // The same, and the folder has been read.
  void endAndListFolder() {
    QSignalSpy listed(window, &MainWindow::folderListed);
    playToTheEnd();
    QVERIFY(listed.wait(5000));
  }

 private slots:
  void init() {
    engine = new FakeEngine;
    QFile::remove(dir.filePath("resume.tsv"));
    QFile::remove(dir.filePath("settings.ini"));
    createWindow(AppSettings{});
  }

  void cleanup() {
    delete window;
    window = nullptr;
    delete engine;
  }

  void idleShowsNoTextAndKeysWithoutFile() {
    QVERIFY(window->centerText().isEmpty());
    QTest::keyClick(window, Qt::Key_Right);
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(engine->seeks.empty());
  }

  // What a Bangla, Russian or French keyboard sends: the letter it writes, and the key's place.
  void shortcutsOnOtherKeyboardLayouts_data() {
    QTest::addColumn<int>("key");
    QTest::addColumn<int>("place");  // evdev
    QTest::addColumn<bool>("mutes");
    QTest::newRow("Bangla on M") << 0x09ae << 50 << true;         // ম
    QTest::newRow("Bangla sign on M") << 0x0983 << 50 << true;    // ঃ
    QTest::newRow("danda on M") << 0x0964 << 50 << true;          // ।
    QTest::newRow("no single letter") << int(Qt::Key_unknown) << 50 << true;
    QTest::newRow("Russian on M") << 0x042c << 50 << true;
    QTest::newRow("Bangla M elsewhere") << 0x09ae << 21 << false;  // the place counts
    QTest::newRow("Latin M elsewhere") << int(Qt::Key_M) << 39 << true;  // the letter counts
    QTest::newRow("French comma on M") << int(Qt::Key_Comma) << 50 << false;
    QTest::newRow("a letter with an accent") << 0xc9 << 50 << false;
    QTest::newRow("a function key") << int(Qt::Key_F5) << 50 << false;
    QTest::newRow("no place") << 0x09ae << -8 << false;
  }
  void shortcutsOnOtherKeyboardLayouts() {
    QFETCH(int, key);
    QFETCH(int, place);
    QFETCH(bool, mutes);
#ifdef Q_OS_WIN
    const quint32 native = static_cast<quint32>(qMax(place, 0));
#else
    const quint32 native = static_cast<quint32>(place + 8);
#endif
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, native, 0, 0);
    QApplication::sendEvent(window, &press);
    QCOMPARE(engine->s.muted, mutes);
  }

  void seekAndVolumeKeys() {
    const QString video = dir.filePath("clip.mp4");
    touch(video);
    openAndLoad(video);
    engine->s.position = 50;
    QTest::keyClick(window, Qt::Key_Right);
    QCOMPARE(engine->seeks.back(), 55.0);
    emit engine->playbackRestarted();
    QTest::keyClick(window, Qt::Key_Left);
    QCOMPARE(engine->seeks.back(), 50.0);
    QCOMPARE(window->osdText(), QStringLiteral("0:50 / 1:40"));
    // The seek OSD follows where playback really is: keyframe seeks land past the target.
    engine->s.position = 57.4;
    emit engine->positionChanged(57.4);
    QCOMPARE(window->osdText(), QStringLiteral("0:57 / 1:40"));

    engine->s.volume = 97;
    QTest::keyClick(window, Qt::Key_Up);
    QCOMPARE(engine->s.volume, 100.0);
    emit engine->positionChanged(60);  // any other message stops following the position
    QVERIFY(window->osdText().startsWith(QStringLiteral("Volume")));
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(engine->s.volume, 95.0);
  }

  void subtitleDelayAndSizeKeys() {
    const QString video = dir.filePath("subs.mp4");
    touch(video);
    openAndLoad(video);
    QTest::keyClick(window, Qt::Key_X);
    QCOMPARE(window->osdText(), QStringLiteral("No subtitles"));
    QCOMPARE(engine->s.subtitleDelay, 0.0);

    chobi::core::Track track;
    track.id = 1;
    track.type = chobi::core::TrackType::Subtitle;
    track.selected = true;
    engine->t = {track};
    QTest::keyClick(window, Qt::Key_X);
    QCOMPARE(window->osdText(), QStringLiteral("Subtitles 0.1 s later"));
    QTest::keyClick(window, Qt::Key_Z);
    QTest::keyClick(window, Qt::Key_Z);
    QCOMPARE(window->osdText(), QStringLiteral("Subtitles 0.1 s earlier"));
    QKeyEvent held(QEvent::KeyPress, Qt::Key_Z, Qt::NoModifier, QStringLiteral("z"), true);
    QApplication::sendEvent(window, &held);
    QApplication::sendEvent(window, &held);
    QCOMPARE(engine->s.subtitleDelay, -0.3);

    // However the keyboard layout produces the character.
    QTest::keyClick(window, Qt::Key_Plus, Qt::ShiftModifier);
    QCOMPARE(window->osdText(), QStringLiteral("Subtitle size 110%"));
    QTest::keyClick(window, Qt::Key_Plus);
    QTest::keyClick(window, Qt::Key_Equal);
    QTest::keyClick(window, Qt::Key_Plus, Qt::KeypadModifier);
    QCOMPARE(engine->s.subtitleScale, 1.4);
    QTest::keyClick(window, Qt::Key_Minus);
    QTest::keyClick(window, Qt::Key_Minus, Qt::KeypadModifier);
    QCOMPARE(window->osdText(), QStringLiteral("Subtitle size 120%"));
  }

  void speedAndNightModeKeys() {
    QTest::keyClick(window, Qt::Key_BracketRight);
    QCOMPARE(engine->s.speed, 1.25);
    QCOMPARE(window->osdText(), QString::fromUtf8(u8"Speed 1.25×"));
    QTest::keyClick(window, Qt::Key_BracketLeft);
    QTest::keyClick(window, Qt::Key_BracketLeft);
    QCOMPARE(engine->s.speed, 0.75);
    QTest::keyClick(window, Qt::Key_Backslash);
    QCOMPARE(engine->s.speed, 1.0);
    QTest::keyClick(window, Qt::Key_D);
    QVERIFY(engine->s.nightMode);
    QCOMPARE(window->osdText(), QStringLiteral("Night mode on"));
    engine->setNightMode(false);  // the engine couldn't
    emit engine->warningRaised(QStringLiteral("Night mode doesn't work"));
    QCOMPARE(window->osdText(), QStringLiteral("Night mode doesn't work"));
    QTest::keyClick(window, Qt::Key_D);
    QVERIFY(engine->s.nightMode);
  }

  void wheelChangesVolumeOverTheSeekBarToo() {
    const QString video = dir.filePath("clip.mp4");
    touch(video);
    openAndLoad(video);
    engine->s.volume = 50;
    auto* slider = window->findChild<chobi::SeekSlider*>();
    QVERIFY(slider);
    // Through the window system: Qt does not pass synthetic wheel events on to parent widgets.
    QTest::wheelEvent(window->windowHandle(), slider->mapTo(window, slider->rect().center()),
                      QPoint(0, 120));
    QTRY_COMPARE(engine->s.volume, 55.0);
    QVERIFY(engine->seeks.empty());
  }

  void hoveringTheSeekBarShowsTheTimeThere() {
    const QString video = dir.filePath("clip.mp4");
    touch(video);
    openAndLoad(video, 5532);
    engine->setPaused(false);
    auto* bar = window->findChild<chobi::ControlsBar*>();
    auto* slider = window->findChild<chobi::SeekSlider*>();
    auto* hint = window->findChild<chobi::SeekHint*>();
    QVERIFY(hint && !hint->isVisible());
    // Through the window system, so that entering, leaving and what lies on top all count.
    const auto mouseTo = [&](const QPoint& p) { QTest::mouseMove(window->windowHandle(), p); };
    const auto at = [&](int x) { return slider->mapTo(window, QPoint(x, slider->height() / 2)); };

    for (const QSize size : {QSize(1280, 720), QSize(960, 540), QSize(500, 340), QSize(360, 220)}) {
      window->resize(size);
      QTRY_COMPARE(window->size(), size);
      int width = 0;
      for (int x : {1, slider->width() / 3, slider->width() / 2, slider->width() - 2}) {
        engine->seekAbsolute(x < slider->width() / 2 ? 5000 : 100, true);  // handle elsewhere
        mouseTo(at(x));
        QTRY_VERIFY(hint->isVisible());
        QVERIFY(window->rect().contains(hint->geometry()));
        QVERIFY(hint->geometry().bottom() < bar->geometry().top());
        QVERIFY(qAbs(hint->geometry().center().x() - at(x).x()) <= 1);
        QVERIFY(width == 0 || hint->width() == width);
        width = hint->width();
        const QString shown = hint->text();
        QTest::mouseClick(window->windowHandle(), Qt::LeftButton, {}, at(x));
        QCOMPARE(shown, QString::fromStdString(
                            chobi::core::formatTime(engine->seeks.back(), true)));
        QVERIFY(bar->isVisible());
      }
      mouseTo(QPoint(size.width() / 2, 5));
      QTRY_VERIFY(!hint->isVisible());
    }

    // Kept inside the window even if the bar reached its edges.
    slider->setGeometry(0, 0, bar->width(), 28);
    mouseTo(at(1));
    QTRY_VERIFY(hint->isVisible());
    QCOMPARE(hint->geometry().left(), bar->geometry().left());
    mouseTo(at(slider->width() - 2));
    QTRY_COMPARE(hint->geometry().right(), bar->geometry().right());

    engine->finishLoading(600);  // under an hour: no hours
    mouseTo(at(slider->width() / 2));
    QTRY_VERIFY(hint->isVisible());
    QCOMPARE(hint->text().count(QLatin1Char(':')), 1);
    engine->finishLoading(0);  // e.g. a live stream
    QVERIFY(!hint->isVisible());
    mouseTo(at(slider->width() / 3));
    QTest::qWait(20);
    QVERIFY(!hint->isVisible());
  }

  void seekHintNamesTheChapter() {
    const QString video = dir.filePath("clip.mp4");
    touch(video);
    openAndLoad(video, 5532);
    auto* bar = window->findChild<chobi::ControlsBar*>();
    auto* slider = window->findChild<chobi::SeekSlider*>();
    auto* hint = window->findChild<chobi::SeekHint*>();
    const auto hoverAt = [&](double seconds) {
      const QPointF p(slider->xFor(seconds), slider->height() / 2.0);
      QMouseEvent move(QEvent::MouseMove, p, slider->mapToGlobal(p), Qt::NoButton, Qt::NoButton,
                       Qt::NoModifier);
      QApplication::sendEvent(slider, &move);
    };
    const QString bangla = QString::fromUtf8(u8"সোনার বাংলা");
    // In a narrow window the handle at the start would cover the first mark, and show its own time.
    engine->seekAbsolute(2300, true);
    for (const QSize size : {QSize(1280, 720), QSize(500, 340), QSize(360, 220)}) {
      window->resize(size);
      QTRY_COMPARE(window->size(), size);
      engine->c.clear();
      emit engine->chaptersChanged();
      hoverAt(2000);
      const QSize plain = hint->size();
      QCOMPARE(hint->chapter(), QString());
      engine->c = {{600, bangla.toStdString()}, {1500, "<b>Q&A</b>"}, {3000, ""},
                   {4000, std::string(500, 'w')}};
      emit engine->chaptersChanged();  // under a still mouse
      QCOMPARE(hint->chapter(), QStringLiteral("<b>Q&A</b>"));  // as written, not as markup
      QVERIFY(hint->height() > plain.height());
      hoverAt(600);  // on the mark: already the new chapter
      QCOMPARE(hint->chapter(), bangla);
      QCOMPARE(hint->text(), QStringLiteral("0:10:00"));
      hoverAt(3500);
      QCOMPARE(hint->chapter(), QStringLiteral("Chapter 3"));
      for (double t : {4000.0, 5531.0}) {
        hoverAt(t);
        QVERIFY(hint->chapter().endsWith(QChar(0x2026)));
        QVERIFY(window->rect().contains(hint->geometry()));
        QVERIFY(hint->geometry().bottom() < bar->geometry().top());
      }
      hoverAt(300);  // before the first one
      QCOMPARE(hint->chapter(), QString());
      QCOMPARE(hint->size(), plain);
    }
  }

  void chapterAndRepeatKeys() {
    const QString video = dir.filePath("clip.mp4");
    touch(video);
    openAndLoad(video);
    QTest::keyClick(window, Qt::Key_Right, Qt::ControlModifier);
    QCOMPARE(window->osdText(), QStringLiteral("No chapters"));
    engine->c = {{0, "Intro"}, {30, ""}};
    emit engine->chaptersChanged();
    auto* slider = window->findChild<chobi::SeekSlider*>();
    QCOMPARE(slider->chapterMarks().size(), std::size_t{1});
    QTest::keyClick(window, Qt::Key_Right, Qt::ControlModifier);
    QCOMPARE(engine->seeks.back(), 30.0);
    QCOMPARE(window->osdText(), QStringLiteral("Chapter 2"));
    QTest::keyClick(window, Qt::Key_Left, Qt::ControlModifier);
    QCOMPARE(window->osdText(), QStringLiteral("Intro"));

    const QImage plain = slider->grab().toImage();
    QTest::keyClick(window, Qt::Key_L);
    engine->seekAbsolute(20, true);
    emit engine->playbackRestarted();
    QTest::keyClick(window, Qt::Key_L);
    QCOMPARE(window->osdText(), QStringLiteral("Repeating 0:00 – 0:20"));
    QVERIFY(slider->grab().toImage() != plain);
    engine->open("next", 0, {});
    QCOMPARE(slider->grab().toImage(), plain);
  }

  void repeatingAtTheEndStaysWithTheVideo() {
    const QStringList v = makeFolder("repeat", {"Show S01E01.mkv", "Show S01E02.mkv"});
    openAndLoad(v[0]);
    engine->s.position = 80;
    QTest::keyClick(window, Qt::Key_L);
    endAndListFolder();
    QVERIFY(!window->nextEpisodeText().isEmpty());
    QTest::keyClick(window, Qt::Key_L);
    QCOMPARE(window->nextEpisodeText(), QString());
    QCOMPARE(engine->s.loopEnd, 100.0);
    QCOMPARE(engine->seeks.back(), 80.0);
    QVERIFY(!engine->s.paused);
  }

  void seekHintShowsPictures() {
    const QString video = dir.filePath("clip.mp4");
    touch(video);
    openAndLoad(video, 5532);
    window->resize(960, 540);
    auto* slider = window->findChild<chobi::SeekSlider*>();
    auto* bar = window->findChild<chobi::ControlsBar*>();
    auto* hint = window->findChild<chobi::SeekHint*>();
    const auto mouse = [&](QEvent::Type type, double share, Qt::MouseButtons buttons) {
      const QPointF p(qRound(share * slider->width()), slider->height() / 2.0);
      const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
      QMouseEvent event(type, p, slider->mapToGlobal(p), button, buttons, Qt::NoModifier);
      QApplication::sendEvent(slider, &event);
    };
    const auto hover = [&](double share) { mouse(QEvent::MouseMove, share, Qt::NoButton); };
    hover(0.30);
    QVERIFY(hint->isVisible() && !hint->hasPictureArea());  // music has no pictures
    const int low = hint->height();

    chobi::core::Track picture;
    picture.id = 1;
    picture.selected = true;
    engine->t = {picture};
    engine->aspect = 2;
    emit engine->tracksChanged();
    emit engine->videoAspectChanged();
    QVERIFY(hint->hasPictureArea());
    QCOMPARE(hint->height(), low + 6 + 112);
    QVERIFY(hint->geometry().bottom() < bar->y());
    QVERIFY(!engine->thumbnails.empty());
    QCOMPARE(engine->thumbnailBox, QSize(224, 126) * window->devicePixelRatioF());
    QVERIFY(hint->picture().isNull());
    QImage red(224, 112, QImage::Format_RGB32);
    red.fill(Qt::red);
    emit engine->thumbnailReady(engine->thumbnails.back(), red);
    QCOMPARE(hint->picture(), red);
    const QImage shown = hint->grab().toImage();
    QCOMPARE(shown.pixelColor(shown.width() / 2, shown.height() / 3), QColor(Qt::red));

    // Again at a place seen before: no work for the engine.
    hover(0.40);
    const std::size_t asked = engine->thumbnails.size();
    hover(0.30);
    QCOMPARE(engine->thumbnails.size(), asked);
    // While dragging, the video itself shows where it goes.
    mouse(QEvent::MouseButtonPress, 0.30, Qt::LeftButton);
    mouse(QEvent::MouseMove, 0.35, Qt::LeftButton);
    QVERIFY(hint->isVisible() && !hint->hasPictureArea());
    mouse(QEvent::MouseButtonRelease, 0.35, Qt::NoButton);
    hover(0.50);
    QVERIFY(hint->hasPictureArea());
    // No room.
    window->resize(500, 220);
    hover(0.10);
    QVERIFY(hint->isVisible() && !hint->hasPictureArea());
    window->resize(960, 540);
    hover(0.30);
    QVERIFY(hint->hasPictureArea());

    // This one has none after all.
    emit engine->thumbnailReady(1, QImage());
    QVERIFY(hint->isVisible() && !hint->hasPictureArea());
    openAndLoad(video, 5532);  // a new chance
    hover(0.31);
    QVERIFY(hint->hasPictureArea());
    AppSettings off = window->settings();
    off.seekPreview = false;
    window->applySettings(off);
    QVERIFY(!hint->hasPictureArea());
    waitForBackground();
    QVERIFY(!store->load().seekPreview);

    off.seekPreview = true;
    window->applySettings(off);
    window->openLocation("https://example.com/video.mp4");
    engine->finishLoading(5532);
    hover(0.32);
    QVERIFY(hint->isVisible() && !hint->hasPictureArea());
  }

  void seekHintGoesWithTheControls() {
    const QString video = dir.filePath("clip.mp4");
    touch(video);
    openAndLoad(video, 5532);
    engine->setPaused(false);
    auto* slider = window->findChild<chobi::SeekSlider*>();
    auto* hint = window->findChild<chobi::SeekHint*>();
    const auto hover = [&](int nudge) {
      QTest::mouseMove(window->windowHandle(),
                       slider->mapTo(window, slider->rect().center() + QPoint(nudge, 0)));
    };
    hover(0);
    QTRY_VERIFY(hint->isVisible());
    QTest::qWait(3000);  // longer than the controls stay: not while the mouse is on them
    QVERIFY(window->controlsVisible());
    QVERIFY(hint->isVisible());

    window->setFullscreen(true);
    QTRY_VERIFY(window->isFullscreen());
    QTRY_VERIFY(!hint->isVisible());  // the bar moved away from the mouse
    hover(1);
    QTRY_VERIFY(hint->isVisible());
    QVERIFY(window->rect().contains(hint->geometry()));
    window->findChild<chobi::ControlsBar*>()->hide();
    QVERIFY(!hint->isVisible());
  }

  void seekHintPaintsOnlyWhenItChanges() {
    const QString video = dir.filePath("clip.mp4");
    touch(video);
    openAndLoad(video, 600);
    auto* slider = window->findChild<chobi::SeekSlider*>();
    auto* hint = window->findChild<chobi::SeekHint*>();
    const auto hover = [&](double x) {
      const QPointF p(x, slider->height() / 2.0);
      QMouseEvent move(QEvent::MouseMove, p, slider->mapToGlobal(p), Qt::NoButton, Qt::NoButton,
                       Qt::NoModifier);
      QApplication::sendEvent(slider, &move);
    };
    hover(200);
    QTRY_VERIFY(hint->isVisible());
    QTest::qWait(100);
    struct Counter : QObject {
      int events = 0;
      bool eventFilter(QObject*, QEvent* e) override {
        if (e->type() == QEvent::Paint || e->type() == QEvent::Move) ++events;
        return false;
      }
    } counter;
    hint->installEventFilter(&counter);
    hover(200.2);  // the same pixel
    emit engine->positionChanged(3);
    QTest::qWait(300);
    QCOMPARE(counter.events, 0);
    hover(260);
    QTRY_VERIFY(counter.events > 0);
  }

  void heldArrowRepeatsLikeMpv() {
    // Stock mpv repeats a held key after 200 ms, 40 times a second, whatever the desktop says
    // (GNOME: after 500 ms, 33 a second). The desktop's own repeats are ignored for seeking.
    const QString video = dir.filePath("held.mp4");
    touch(video);
    openAndLoad(video, 10000);
    engine->s.position = 1000;
    QTest::keyPress(window, Qt::Key_Right);
    QCOMPARE(engine->seeks.size(), std::size_t{1});
    QKeyEvent desktopRepeat(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier, QString(), true);
    QApplication::sendEvent(window, &desktopRepeat);
    QTest::qWait(150);
    QCOMPARE(engine->seeks.size(), std::size_t{1});  // still inside the 200 ms delay
    QTest::qWait(250);
    QTest::keyRelease(window, Qt::Key_Right);
    const std::size_t held = engine->seeks.size();
    QVERIFY2(held >= 5, qPrintable(QString::number(held)));
    QTest::qWait(100);
    QCOMPARE(engine->seeks.size(), held);  // stops on release

    QTest::keyPress(window, Qt::Key_Left);
    QFocusEvent focusOut(QEvent::FocusOut, Qt::ActiveWindowFocusReason);
    QApplication::sendEvent(window, &focusOut);  // the release goes to another window
    QTest::qWait(300);
    QCOMPARE(engine->seeks.size(), held + 1);
  }

  void spaceMuteFullscreen() {
    const QString video = dir.filePath("clip2.mkv");
    touch(video);
    openAndLoad(video);
    engine->s.paused = false;
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(engine->s.paused);
    QTest::keyClick(window, Qt::Key_M);
    QVERIFY(engine->s.muted);
    QTest::keyClick(window, Qt::Key_F);
    QTRY_VERIFY(window->isFullscreen());
    QTest::keyClick(window, Qt::Key_F);
    QTRY_VERIFY(!window->isFullscreen());
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(window->isFullscreen());
    QTest::keyClick(window, Qt::Key_Enter, Qt::KeypadModifier);  // numpad Enter
    QTRY_VERIFY(!window->isFullscreen());
  }

  void leavingFullscreenRestoresMaximized() {
    window->showMaximized();
    QTRY_VERIFY(window->isMaximized());
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(window->isFullscreen());
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(!window->isFullscreen());
    QTRY_VERIFY(window->isMaximized());
  }

  void backspacePausesLeavesFullscreenAndMinimizes() {
    const QString video = dir.filePath("clip3.mkv");
    touch(video);
    openAndLoad(video);
    engine->s.paused = false;
    window->setFullscreen(true);
    QTRY_VERIFY(window->isFullscreen());
    QTest::keyClick(window, Qt::Key_Backspace);
    QVERIFY(engine->s.paused);
    QTRY_VERIFY(!window->isFullScreen());
    QTRY_VERIFY(window->windowState().testFlag(Qt::WindowMinimized));
    QVERIFY(window->isVisible());  // minimized, never closed
  }

  void ctrlQCloses() {
    QTest::keyClick(window, Qt::Key_Q, Qt::ControlModifier);
    QTRY_VERIFY(!window->isVisible());
  }

  void escapeClosesAndSavesThePosition() {
    const QString video = dir.filePath("clip4.mkv");
    touch(video);
    openAndLoad(video, 600);
    engine->s.position = 120;
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!window->isVisible());
    waitForBackground();
    QCOMPARE(resume->lookup(keyFor("clip4.mkv")).value_or(-1), 120.0);
  }

  void anotherLaunchPlaysHereAndComesForward() {
    const QString first = dir.filePath("first.mp4");
    const QString second = dir.filePath("second.mp4");
    touch(first);
    touch(second);
    openAndLoad(first);
    window->showMinimized();
    QTRY_VERIFY(window->isMinimized());

    QSignalSpy probed(window, &MainWindow::probeFinished);
    window->openFromAnotherLaunch({second}, {});
    QVERIFY(probed.wait(5000));
    QCOMPARE(window->currentLocation(), second);
    QCOMPARE(QString::fromStdString(engine->opened.back().location), second);
    QTRY_VERIFY(!window->isMinimized());

    const std::size_t opens = engine->opened.size();
    window->openFromAnotherLaunch({}, {});  // plain relaunch: nothing new to play
    QCOMPARE(engine->opened.size(), opens);
    QCOMPARE(window->currentLocation(), second);
  }

  void controlBarShowsTimeLeft() {
    const QString video = dir.filePath("clip5.mkv");
    touch(video);
    openAndLoad(video, 100);
    emit engine->positionChanged(30.4);
    const QString minus = QString(QChar(0x2212));
    QStringList texts;
    for (const QLabel* label : window->findChildren<QLabel*>()) texts << label->text();
    QVERIFY2(texts.contains(QStringLiteral("0:30")), qPrintable(texts.join(" | ")));
    QVERIFY2(texts.contains(minus + QStringLiteral("1:10 / 1:40")), qPrintable(texts.join(" | ")));
  }

  void fullscreenTitleBarShowsTheTitleAndCloses() {
    const QString video = dir.filePath("clip6.mkv");
    touch(video);
    openAndLoad(video);
    QVERIFY(window->controlsVisible());
    QVERIFY(!window->titleBarVisible());  // windowed: the system title bar is there
    window->setFullscreen(true);
    QTRY_VERIFY(window->titleBarVisible());
    QStringList texts;
    for (const QLabel* label : window->findChildren<QLabel*>()) texts << label->text();
    QVERIFY2(texts.contains(QStringLiteral("clip6.mkv")), qPrintable(texts.join(" | ")));
    int waysOut = 0;
    for (const QToolButton* b : window->findChildren<QToolButton*>()) {
      if (b->isVisible() && b->toolTip() == QStringLiteral("Exit fullscreen (F)")) ++waysOut;
    }
    QCOMPARE(waysOut, 1);  // on the control bar only
    window->setFullscreen(false);
    QTRY_VERIFY(!window->titleBarVisible());
    window->setFullscreen(true);
    QTRY_VERIFY(window->titleBarVisible());
    auto* close = window->findChild<QToolButton*>(QStringLiteral("close"));
    QVERIFY(close);
    close->click();
    QTRY_VERIFY(!window->isVisible());
  }

  // Paused in fullscreen, the bars go too, and a mouse move or leaving fullscreen brings them back.
  // In a window they stay while paused.
  void barsHideWhilePausedInFullscreenOnly() {
    openAndLoad(makeFolder("paused", {"clip.mkv"}).first());
    engine->setPaused(true);
    window->setFullscreen(true);
    QTRY_VERIFY(window->titleBarVisible());
    QTRY_VERIFY_WITH_TIMEOUT(!window->controlsVisible(), 10000);
    QVERIFY(!window->titleBarVisible());

    const QPointF middle = window->rect().center();
    QMouseEvent move(QEvent::MouseMove, middle, window->mapToGlobal(middle), Qt::NoButton,
                     Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(window, &move);
    QVERIFY(window->controlsVisible());
    QVERIFY(window->titleBarVisible());
    QTRY_VERIFY_WITH_TIMEOUT(!window->controlsVisible(), 10000);

    window->setFullscreen(false);
    QTRY_VERIFY(window->controlsVisible());
    QTest::qWait(3000);  // longer than the bars take to hide
    QVERIFY(window->controlsVisible());
  }

  // Going fullscreen with the button leaves the mouse on the bar.
  void barsHideUnderAMouseThatRests() {
    openAndLoad(makeFolder("resting", {"clip.mkv"}).first());
    window->setFullscreen(true);
    QTRY_VERIFY(window->titleBarVisible());
    QTRY_COMPARE(window->size(), window->screen()->size());
    auto* bar = window->findChild<chobi::ControlsBar*>();
    const auto pointAt = [bar](int x, int y) {
      QCursor::setPos(bar->mapToGlobal(bar->rect().center() + QPoint(x, y)));
    };
    for (int i = 0; i < 40; ++i) {  // longer than the bars take to hide
      pointAt(i % 2 * 20, 0);
      QTest::qWait(100);
      QVERIFY(bar->underMouse());
      QVERIFY(window->controlsVisible());
    }
    for (int i = 0; i < 12; ++i) {  // in use without moving
      QTest::qWait(500);
      QTest::mouseClick(bar, Qt::LeftButton);
      QVERIFY(window->controlsVisible());
    }
    QTRY_VERIFY_WITH_TIMEOUT(!window->controlsVisible(), 10000);
    QVERIFY(!window->titleBarVisible());
    QTest::qWait(500);  // Qt reports the mouse once more, now over the picture
    QVERIFY(!window->controlsVisible());
    pointAt(0, -100);
    QTRY_VERIFY(window->controlsVisible());
    QVERIFY(window->titleBarVisible());
  }

  // A title comes out of the file. "<img src=//server/x>" in it must stay text.
  void titleIsNeverRichText() {
    const QString title = QStringLiteral("<img src='file:///x.png'> Tom & Jerry");
    engine->s.mediaTitle = title.toStdString();
    emit engine->mediaTitleChanged(title);
    int found = 0;
    for (const QLabel* label : window->findChildren<QLabel*>()) {
      if (label->toolTip().isEmpty() || !label->toolTip().contains("Tom")) continue;
      ++found;
      QCOMPARE(label->textFormat(), Qt::PlainText);
      QVERIFY2(label->toolTip().contains("&lt;img"), qPrintable(label->toolTip()));
    }
    QCOMPARE(found, 1);
  }

  void dropUnicodePathWithSpacesAndDiscoverSubtitles() {
    const QString base = QString::fromUtf8(u8"ছবি টেস্ট ✓ 100% Movie");
    const QString video = dir.filePath(base + ".mkv");
    touch(video);
    touch(dir.filePath(base + ".en.srt"));
    touch(dir.filePath(base + ".bn.srt"));
    touch(dir.filePath(base + " Part2.srt"));  // unrelated
    touch(dir.filePath("Other.srt"));          // unrelated

    QSignalSpy probed(window, &MainWindow::probeFinished);
    drop(window, {QUrl::fromLocalFile(video)});
    QVERIFY(probed.wait(5000));

    QCOMPARE(QString::fromStdString(engine->opened.back().location), video);
    const auto& subs = engine->opened.back().subtitles;
    QCOMPARE(subs.size(), std::size_t{2});
    QCOMPARE(QString::fromStdString(subs[0].path), dir.filePath(base + ".bn.srt"));  // preferred
    QVERIFY(subs[0].select);
    QCOMPARE(subs[0].language, std::string("bn"));
    QVERIFY(!subs[1].select);
  }

  // The subtitles of the video opened last, as paths from `folder`.
  QStringList subtitlesIn(const QString& folder) const {
    QStringList out;
    for (const auto& s : engine->opened.back().subtitles) {
      out << QDir(dir.filePath(folder)).relativeFilePath(QString::fromStdString(s.path));
    }
    return out;
  }

  void findsSubtitlesInASubfolder() {
    // One film: its subtitles may be named by language alone.
    const QString film = makeFolder("film", {"Film.mkv", "Film.nfo", "English.srt"}).front();
    makeFolder("film/SUBS", {"2_English.srt", "3_English (SDH).srt", "Bangla.srt", "Film.fr.srt",
                             "Other Film.srt"});
    makeFolder("film/SUBS/Deeper", {"German.srt"});
    QDir(dir.path()).mkpath("film/SUBS/Italian.srt");  // a folder, not a file
    openAndLoad(film);
    QCOMPARE(subtitlesIn("film"), (QStringList{"SUBS/Bangla.srt", "SUBS/2_English.srt",
                                               "SUBS/3_English (SDH).srt", "SUBS/Film.fr.srt"}));
    const auto& subs = engine->opened.back().subtitles;
    QVERIFY(subs[0].select);
    QCOMPARE(subs[1].title, std::string("English"));
    QCOMPARE(subs[1].language, std::string("en"));
    QCOMPARE(subs[2].title, std::string("SDH"));

    // Languages the user doesn't read are there to choose from, but don't start by themselves.
    const QString foreign = makeFolder("foreign", {"Film.mkv"}).front();
    makeFolder("foreign/Subs", {"2_Arabic.srt", "3_Chinese.srt"});
    openAndLoad(foreign);
    QCOMPARE(engine->opened.back().subtitles.size(), std::size_t{2});
    QVERIFY(!engine->opened.back().subtitles[0].select);

    // A season: only what carries the episode's name.
    const QString episode =
        makeFolder("season", {"Show.S01E01.mkv", "Show.S01E02.mkv", "Show.S01E01.en.srt"}).front();
    makeFolder("season/Subs", {"English.srt", "Show.S01E01.en.srt", "Show.S01E02.en.srt"});
    makeFolder("season/Subs/Show.S01E01", {"2_English.srt", "bn.srt"});
    makeFolder("season/Subs/Show.S01E02", {"2_English.srt", "bn.srt"});
    openAndLoad(episode);
    QCOMPARE(subtitlesIn("season"),
             (QStringList{"Subs/Show.S01E01/bn.srt", "Show.S01E01.en.srt",
                          "Subs/Show.S01E01.en.srt", "Subs/Show.S01E01/2_English.srt"}));
  }

  void subtitleFoldersThatLeadBackAreHarmless() {
#ifdef Q_OS_WIN
    QSKIP("symbolic links need special rights on Windows");
#endif
    const QString film = makeFolder("circle", {"Film.mkv", "Film.en.srt"}).front();
    QVERIFY(QFile::link(dir.filePath("circle"), dir.filePath("circle/Subs")));
    QVERIFY(QFile::link("Subtitles", dir.filePath("circle/Subtitles")));  // to itself
    openAndLoad(film);
    QCOMPARE(subtitlesIn("circle"), QStringList{"Film.en.srt"});

    const QString other = makeFolder("circle2", {"Film.mkv"}).front();
    makeFolder("circle2/Subs", {"English.srt"});
    QVERIFY(QFile::link(dir.filePath("circle2/Subs"), dir.filePath("circle2/Subs/Film")));
    openAndLoad(other);
    QCOMPARE(subtitlesIn("circle2"), QStringList{"Subs/English.srt"});
  }

  void dropSwitchesCleanlyWhilePlaying() {
    const QString a = dir.filePath("a.mp4");
    const QString b = dir.filePath("b.mp4");
    touch(a);
    touch(b);
    openAndLoad(a);
    QSignalSpy probed(window, &MainWindow::probeFinished);
    drop(window, {QUrl::fromLocalFile(b)});
    QVERIFY(probed.wait(5000));
    QCOMPARE(QString::fromStdString(engine->opened.back().location), b);
    QCOMPARE(window->currentLocation(), b);
  }

  void cliArgumentFormsResolveToTheSameFile() {
    const QString video = dir.filePath("space name.mp4");
    touch(video);
    for (const QString& arg : {video, QUrl::fromLocalFile(video).toString()}) {
      QSignalSpy probed(window, &MainWindow::probeFinished);
      window->openLocation(arg);
      QVERIFY(probed.wait(5000));
      QCOMPARE(QString::fromStdString(engine->opened.back().location), video);
    }
  }

  void missingFileShowsError() {
    QSignalSpy probed(window, &MainWindow::probeFinished);
    window->openLocation(dir.filePath("does-not-exist.mkv"));
    QVERIFY(probed.wait(5000));
    QVERIFY(engine->opened.empty());
    QVERIFY(window->centerText().contains("Cannot play"));
    QVERIFY(window->centerText().contains("not found"));
  }

  void missingFileStopsTheVideoThatWasPlaying() {
    const QString video = dir.filePath("playing.mkv");
    touch(video);
    openAndLoad(video);
    QVERIFY(engine->s.loaded);
    QSignalSpy probed(window, &MainWindow::probeFinished);
    window->openLocation(makeFolder("nothing to play", {"notes.txt"}).front().section('/', 0, -2));
    QVERIFY(probed.wait(5000));
    QVERIFY(window->centerText().contains("Cannot play"));
    QVERIFY(!engine->s.loaded);  // not still playing behind the message
  }

  void engineFailureShowsError() {
    const QString video = dir.filePath("broken.mkv");
    touch(video);
    QSignalSpy probed(window, &MainWindow::probeFinished);
    window->openLocation(video);
    QVERIFY(probed.wait(5000));
    emit engine->fileFailed("Unsupported or unrecognized file format.");
    QVERIFY(window->centerText().contains("Unsupported"));
  }

  // --- Next and previous video --------------------------------------------------------------

  void nextAndPreviousKeysFollowTheFolder() {
    const QStringList v =
        makeFolder("order", {"Clip 1.mkv", "clip 2.mp4", "Clip 10.mkv", "Other film.avi"});
    touch(dir.filePath("order/Clip 3.srt"));
    openAndLoad(v[1]);
    const auto press = [this](Qt::Key key, const QString& expected) {
      QSignalSpy probed(window, &MainWindow::probeFinished);
      QTest::keyClick(window, key);
      QTRY_COMPARE(probed.size(), 1);
      QCOMPARE(lastOpened(), expected);
      engine->finishLoading(100);
    };
    press(Qt::Key_N, v[2]);
    press(Qt::Key_PageDown, v[3]);  // any video counts for the keys
    press(Qt::Key_P, v[2]);
    press(Qt::Key_PageUp, v[1]);
    press(Qt::Key_P, v[0]);

    const std::size_t opened = engine->opened.size();
    QSignalSpy listed(window, &MainWindow::folderListed);
    QTest::keyClick(window, Qt::Key_P);
    QVERIFY(listed.wait(5000));
    QCOMPARE(window->osdText(), QStringLiteral("No previous video in this folder"));
    QCOMPARE(engine->opened.size(), opened);  // keeps playing
    QVERIFY(engine->s.loaded);

    // Presses made while the folder is still being read add up.
    listed.clear();
    QTest::keyClick(window, Qt::Key_N);
    QTest::keyClick(window, Qt::Key_N);
    QTRY_COMPARE(lastOpened(), v[2]);
    engine->finishLoading(100);

    window->openLocation(v[3]);
    QTRY_COMPARE(lastOpened(), v[3]);
    QTest::keyClick(window, Qt::Key_N);
    QTRY_COMPARE(window->osdText(), QStringLiteral("No next video in this folder"));
  }

  void nextKeyLeavesABrokenFileBehind() {
    const QStringList v = makeFolder("broken", {"1.mkv", "2.mkv", "3.mkv"});
    QSignalSpy probed(window, &MainWindow::probeFinished);
    window->openLocation(v[1]);
    QVERIFY(probed.wait(5000));
    emit engine->fileFailed("Unsupported or unrecognized file format.");
    QTest::keyClick(window, Qt::Key_N);
    QTRY_COMPARE(lastOpened(), v[2]);
  }

  void foldersNamedLikeVideosAreSkipped() {
    const QStringList v = makeFolder("mixed", {"1.mkv", "3.MKV", "2.txt"});
    QDir(dir.path()).mkpath("mixed/2.mkv");
    openAndLoad(v[0]);
    QTest::keyClick(window, Qt::Key_N);
    QTRY_COMPARE(lastOpened(), v[1]);
  }

  // A folder on a drive that is offline can keep a lookup busy for a minute.
  void closingDoesNotWaitForAStuckLookup() {
    const QString video = dir.filePath("stuck.mkv");
    touch(video);
    QThreadPool& pool = chobi::background::lookups();
    const int threads = pool.maxThreadCount();
    pool.setMaxThreadCount(1);
    QSemaphore drive;
    pool.start([&drive] { drive.acquire(); });
    window->openLocation(video);
    QElapsedTimer t;
    t.start();
    window->close();
    delete window;
    window = nullptr;
    const qint64 took = t.elapsed();
    drive.release();
    waitForBackground();  // the lookup finds the window gone
    pool.setMaxThreadCount(threads);
    QVERIFY2(took < 2000, qPrintable(QString::number(took)));
    QVERIFY(engine->opened.empty());
  }

  void streamsHaveNoNextVideo() {
    QTest::keyClick(window, Qt::Key_N);  // nothing open
    QCOMPARE(window->osdText(), QString());
    window->openLocation("https://example.com/Show S01E01.mkv");
    engine->finishLoading(100);
    QTest::keyClick(window, Qt::Key_N);
    QCOMPARE(window->osdText(), QStringLiteral("No next video"));
    playToTheEnd();
    waitForBackground();
    QTest::qWait(50);
    QCOMPARE(window->nextEpisodeText(), QString());
  }

  void nextEpisodePlaysAfterTheCountdown() {
    const QStringList v = makeFolder(
        "show", {"Show S01E01.mkv", "Show S01E01 720p.mkv", "Show S01E02.mkv", "Show S01E05.mkv"});
    resume->record(keyFor("Show S01E01.mkv"), v[0], 300, 0);
    resume->record(keyFor("Show S01E02.mkv"), v[2], 754, 0);
    openAndLoad(v[0], 1000);
    endAndListFolder();
    QCOMPARE(window->nextEpisodeText(), QStringLiteral("Next: Show S01E02"));
    QCOMPARE(window->findChild<chobi::NextEpisodeBar*>()->secondsLeft(), 5);
    QCOMPARE(engine->opened.size(), std::size_t{1});
    QElapsedTimer clock;
    clock.start();
    QTRY_COMPARE_WITH_TIMEOUT(lastOpened(), v[2], 8000);
    QVERIFY2(clock.elapsed() > 4000, qPrintable(QString::number(clock.elapsed())));
    QCOMPARE(window->nextEpisodeText(), QString());
    QCOMPARE(engine->opened.back().start, 754.0);  // its own saved position
    waitForBackground();
    QVERIFY(!resume->lookup(keyFor("Show S01E01.mkv")));  // watched to the end: forgotten
  }

  void theEndCountsOnceMpvHasPausedThere() {
    const QStringList v = makeFolder("pause", {"Show S01E01.mkv", "Show S01E02.mkv"});
    openAndLoad(v[0]);
    engine->s.position = 100;
    engine->s.eofReached = true;
    emit engine->eofReachedChanged(true);
    waitForBackground();
    QTest::qWait(50);
    QCOMPARE(window->nextEpisodeText(), QString());  // Space would still pause, not replay
    engine->setPaused(true);
    QTRY_COMPARE(window->nextEpisodeText(), QStringLiteral("Next: Show S01E02"));
  }

  void nextEpisodeThatArrivedDuringPlaybackIsFound() {
    const QStringList v = makeFolder("late", {"Show S01E01.mkv"});
    openAndLoad(v[0]);
    touch(dir.filePath("late/Show S01E02.mkv"));
    endAndListFolder();
    window->findChild<QPushButton*>("playNext")->click();
    QTRY_COMPARE(lastOpened(), dir.filePath("late/Show S01E02.mkv"));
  }

  void countdownStops_data() {
    QTest::addColumn<int>("how");
    QTest::newRow("Cancel") << 0;
    QTest::newRow("seek back by key") << 1;
    QTest::newRow("seek bar") << 2;
    QTest::newRow("replay with Space") << 3;
    QTest::newRow("minimize") << 4;
    QTest::newRow("engine left the end") << 5;
    QTest::newRow("another video") << 6;
    QTest::newRow("Settings") << 7;
    QTest::newRow("close") << 8;
  }

  void countdownStops() {
    QFETCH(int, how);
    const QStringList v = makeFolder("stop", {"Show S01E01.mkv", "Show S01E02.mkv", "Film.mkv"});
    openAndLoad(v[0]);
    auto* bar = window->findChild<chobi::NextEpisodeBar*>();
    // Once while the notice is shown, once while the folder is still being read.
    for (const bool shown : {true, false}) {
      if (how == 6 && !shown) openAndLoad(v[0]);
      if (shown) {
        endAndListFolder();
        QVERIFY(!window->nextEpisodeText().isEmpty());
      } else {
        window->showNormal();
        playToTheEnd();
      }
      const std::size_t opened = engine->opened.size();
      switch (how) {
        case 0:
          if (!shown) return;
          window->findChild<QPushButton*>("cancelNext")->click();
          break;
        case 1: QTest::keyClick(window, Qt::Key_Left); break;
        case 2: {
          auto* slider = window->findChild<chobi::SeekSlider*>();
          QTest::mouseClick(slider, Qt::LeftButton, {}, QPoint(slider->width() / 2, slider->height() / 2));
          break;
        }
        case 3: QTest::keyClick(window, Qt::Key_Space); break;
        case 4: window->minimize(); break;
        case 5:
          engine->s.eofReached = false;
          emit engine->eofReachedChanged(false);
          break;
        case 6: window->openLocation(v[2]); break;
        case 7:
          QTimer::singleShot(100, this, [] { QApplication::activeModalWidget()->close(); });
          window->openSettings();
          break;
        case 8: window->close(); break;
      }
      waitForBackground();
      QTest::qWait(100);  // late results arrive here
      QVERIFY(bar->isHidden());
      QCOMPARE(bar->secondsLeft(), 0);
      if (how == 6) {
        QCOMPARE(lastOpened(), v[2]);
        QCOMPARE(engine->opened.size(), opened + 1);
      } else {
        QCOMPARE(engine->opened.size(), opened);
      }
      if (how == 3) QCOMPARE(engine->seeks.back(), 0.0);
    }
  }

  void nothingFollowsByItselfWhenItShouldNot_data() {
    QTest::addColumn<QString>("why");
    for (const char* why : {"other films", "switched off", "dragging", "minimized", "cut short",
                            "still opening another"}) {
      QTest::newRow(why) << QString::fromLatin1(why);
    }
  }

  void nothingFollowsByItselfWhenItShouldNot() {
    QFETCH(QString, why);
    if (why == "switched off") {
      AppSettings s;
      s.autoPlayNext = false;
      createWindow(s);
    }
    const QStringList v = why == "other films"
                              ? makeFolder("films", {"Rocky 2.mkv", "Rocky 3.mkv"})
                              : makeFolder("quiet", {"Show S01E01.mkv", "Show S01E02.mkv"});
    openAndLoad(v[0], 1000);
    auto* slider = window->findChild<chobi::SeekSlider*>();
    if (why == "dragging") {
      QTest::mousePress(slider, Qt::LeftButton, {}, QPoint(slider->width() - 3, slider->height() / 2));
      QVERIFY(slider->isSliderDown());
    }
    if (why == "minimized") window->showMinimized();
    if (why == "still opening another") window->openLocation(v[0]);
    if (why == "cut short") {  // an unfinished download
      engine->s.position = 400;
      engine->setPaused(true);
      engine->s.eofReached = true;
      emit engine->eofReachedChanged(true);
    } else {
      playToTheEnd();
    }
    if (why == "dragging") {
      QTest::mouseRelease(slider, Qt::LeftButton, {}, QPoint(slider->width() - 3, slider->height() / 2));
    }
    waitForBackground();
    QTest::qWait(100);
    QVERIFY(window->findChild<chobi::NextEpisodeBar*>()->isHidden());
    QCOMPARE(lastOpened(), v[0]);
  }

  // --- Settings: resume where stopped -------------------------------------------------------

  void resumeOnStartsFromSavedPosition() {
    const QString video = dir.filePath("movie.mkv");
    touch(video);  // 1 byte
    seedPosition("movie.mkv", 754);
    QSignalSpy probed(window, &MainWindow::probeFinished);
    window->openLocation(video);
    QVERIFY(probed.wait(5000));
    QCOMPARE(engine->opened.back().start, 754.0);
  }

  void resumeOffStartsFromBeginningAndSavesNothing() {
    AppSettings s;
    s.resumePlayback = false;
    createWindow(s);
    const QString video = dir.filePath("movie.mkv");
    touch(video);
    seedPosition("movie.mkv", 754);
    openAndLoad(video, 3600);
    QCOMPARE(engine->opened.back().start, 0.0);

    engine->s.position = 1800;
    window->close();  // would save 1800 if resume were on
    waitForBackground();
    QCOMPARE(resume->lookup(keyFor("movie.mkv")).value_or(-1), 754.0);
  }

  // Everything set for one video comes back with it, and only with it.
  void choicesComeBackWithTheirVideo() {
    const QStringList v = makeFolder("choices", {"a.mkv", "b.mkv"});
    const auto tracks = [] {
      std::vector<chobi::core::Track> t(4);
      t[0].id = 1;
      t[0].selected = true;
      for (std::size_t i : {1, 2}) {
        t[i].type = chobi::core::TrackType::Audio;
        t[i].id = static_cast<std::int64_t>(i);
        t[i].selected = i == 1;
      }
      t[3].type = chobi::core::TrackType::Subtitle;
      t[3].id = 1;
      return t;
    };
    engine->t = tracks();
    openAndLoad(v[0], 1000);
    QVERIFY(engine->s.rotation == 0);
    engine->seekAbsolute(100, true);
    engine->setRotation(90);
    engine->setBrightness(20);
    QTest::keyClick(window, Qt::Key_X);  // subtitles later
    QTest::keyClick(window, Qt::Key_A);  // the second audio track
    const double delay = engine->s.subtitleDelay;
    QVERIFY(delay > 0);

    engine->t = tracks();
    openAndLoad(v[1], 1000);
    QCOMPARE(engine->s.rotation, 0);
    QCOMPARE(engine->s.subtitleDelay, 0.0);
    QVERIFY(engine->t[1].selected);
    waitForBackground();

    // Also after a restart, and also when it was watched to the end.
    createWindow(AppSettings{});
    engine->t = tracks();
    openAndLoad(v[0], 1000);
    QCOMPARE(engine->opened.back().start, 100.0);
    QCOMPARE(engine->s.rotation, 90);
    QCOMPARE(engine->s.brightness, 20);
    QCOMPARE(engine->s.subtitleDelay, delay);
    QVERIFY(engine->t[2].selected);
    engine->seekAbsolute(995, true);
    engine->t = tracks();
    openAndLoad(v[1], 1000);
    waitForBackground();
    engine->t = tracks();
    openAndLoad(v[0], 1000);
    QCOMPARE(engine->opened.back().start, 0.0);
    QCOMPARE(engine->s.rotation, 90);

    // A stream has nothing to come back to.
    engine->t = tracks();
    window->openLocation("https://example.com/a.mp4");
    engine->finishLoading(1000);
    QCOMPARE(engine->s.rotation, 0);

    // Without resume, nothing is remembered at all.
    AppSettings off;
    off.resumePlayback = false;
    createWindow(off);
    engine->t = tracks();
    openAndLoad(v[0], 1000);
    QCOMPARE(engine->s.rotation, 0);
  }

  void choicesFollowARenamedVideo() {
    const QString before = dir.filePath("turned.mkv"), after = dir.filePath("turned, renamed.mkv");
    const QString other = dir.filePath("another.mkv");
    writeVideo(before, 'c');
    writeVideo(other, 'd');
    engine->t.resize(1);
    engine->t[0].selected = true;
    openAndLoad(before, 1000);
    engine->seekAbsolute(995, true);  // no position to keep, only this
    engine->setRotation(180);
    openAndLoad(other, 1000);
    QCOMPARE(engine->s.rotation, 0);
    waitForBackground();
    QVERIFY(resume->unfinished().empty());
    QVERIFY(QFile::rename(before, after));
    openAndLoad(after, 1000);
    QCOMPARE(engine->opened.back().start, 0.0);
    QCOMPARE(engine->s.rotation, 180);
  }

  void subtitleLineKeys() {
    chobi::core::Track t;
    t.type = chobi::core::TrackType::Subtitle;
    t.id = 1;
    t.selected = true;
    engine->t = {t};
    engine->s.seekable = true;
    const QStringList v = makeFolder("lines", {"a.mkv", "b.mkv"});
    openAndLoad(v[0], 100);
    QTest::keyClick(window, Qt::Key_Right, Qt::ShiftModifier);
    QTest::keyClick(window, Qt::Key_Left, Qt::ShiftModifier);
    QCOMPARE(engine->lineSteps, std::vector<int>({1, -1}));
    QVERIFY(engine->seeks.empty());  // not the 5 seconds, too
    emit engine->subtitleLineMissing(true);
    QCOMPARE(window->osdText(), QString("No next subtitle line here"));

    engine->s.position = 11;
    engine->showLine(10, 12);
    QTest::keyClick(window, Qt::Key_R);
    QCOMPARE(engine->s.loopStart, 10.0);
    QTest::keyClick(window, Qt::Key_Right, Qt::ShiftModifier);
    engine->showLine(15, 17);
    QCOMPARE(engine->s.loopStart, 15.0);
    openAndLoad(v[1], 100);
    QTest::keyClick(window, Qt::Key_R);  // the line of the video before is gone
    QCOMPARE(engine->s.loopStart, -1.0);
    QCOMPARE(window->osdText(), QString("No subtitle line here"));
  }

  void subtitleLookAndAudioDeviceAreRemembered() {
    AppSettings settings = store->load();
    QVERIFY(settings.subtitleLook == chobi::core::SubtitleLook{});
    settings.subtitleLook = {1, 2, 15};
    settings.audioDevice = "not among the settings that are saved together";
    store->save(settings);
    store->saveAudioDevice("alsa/hw:0");
    AppSettings loaded = store->load();
    QVERIFY(loaded.subtitleLook == settings.subtitleLook);
    QCOMPARE(loaded.audioDevice, QString("alsa/hw:0"));
    store->save(loaded);
    QCOMPARE(store->load().audioDevice, QString("alsa/hw:0"));

    // Changed in a menu, saved when the window closes.
    createWindow(loaded);
    engine->setSubtitleLook({3, 0, 0});
    window->close();
    waitForBackground();
    QCOMPARE(store->load().subtitleLook.color, std::size_t{3});
    QCOMPARE(store->load().audioDevice, QString("alsa/hw:0"));

    // By hand, in the file.
    QFile file(dir.filePath("settings.ini"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("[subtitles]\ncolor=pink\nbackground=\nlift=500\n");
    file.close();
    loaded = SettingsStore(dir.filePath("settings.ini")).load();
    QCOMPARE(loaded.subtitleLook.color, std::size_t{0});
    QCOMPARE(loaded.subtitleLook.lift, chobi::core::kMaxSubtitleLift);
  }

  void positionSavedWhenSwitchingAndRestoredLater() {
    const QString a = dir.filePath("a.mkv");
    const QString b = dir.filePath("b.mkv");
    touch(a);
    touch(b);
    openAndLoad(a, 3600);
    engine->s.position = 1234;
    openAndLoad(b, 3600);  // switching saves a's position
    waitForBackground();
    openAndLoad(a, 3600);
    QCOMPARE(engine->opened.back().start, 1234.0);
  }

  void forgetSavedPositions() {
    touch(dir.filePath("movie.mkv"));
    seedPosition("movie.mkv", 754);
    QVERIFY(resume->lookup(keyFor("movie.mkv")));
    resume->clear();
    QVERIFY(!resume->lookup(keyFor("movie.mkv")));
  }

  void positionsExpireAfterSevenDays() {
    auto now = std::make_shared<std::int64_t>(1'800'000'000);
    const QString file = dir.filePath("week.tsv");
    ResumeService service(file, [now] { return *now; });
    const QString video = dir.filePath("week.mkv");
    touch(video);
    service.record(keyFor("week.mkv"), video, 600, 0);

    *now += 6 * 24 * 3600;  // six days later: still resumes
    QCOMPARE(service.lookup(keyFor("week.mkv")).value_or(-1), 600.0);
    *now += 2 * 24 * 3600;  // eight days after the last watch: gone, also from disk
    QVERIFY(!service.lookup(keyFor("week.mkv")));
    QFile f(file);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY(!f.readAll().contains("week.mkv"));
  }

  void deletedVideoIsForgotten() {
    const QString kept = dir.filePath("kept.mkv");
    const QString gone = dir.filePath("gone.mkv");
    touch(kept);
    touch(gone);
    seedPosition("kept.mkv", 300);
    seedPosition("gone.mkv", 400);
    QVERIFY(QFile::remove(gone));  // the user deletes the video
    QCOMPARE(resume->pruneDeletedVideos(), 1);
    QVERIFY(!resume->lookup(keyFor("gone.mkv")));
    QCOMPARE(resume->lookup(keyFor("kept.mkv")).value_or(-1), 300.0);
  }

  void replacedVideoIsForgotten() {
    const QString video = dir.filePath("replaced.mkv");
    touch(video);
    seedPosition("replaced.mkv", 300);
    QFile f(video);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("a different, longer file");  // same name, different size
    f.close();
    QCOMPARE(resume->pruneDeletedVideos(), 1);
    QVERIFY(!resume->lookup(keyFor("replaced.mkv")));
  }

  void quittingStopsTheSearchForDeletedVideos() {
    touch(dir.filePath("quit.mkv"));
    seedPosition("quit.mkv", 300);
    QVERIFY(QFile::remove(dir.filePath("quit.mkv")));
    resume->stopPruning();
    QCOMPARE(resume->pruneDeletedVideos(), 0);
  }

  void onlyTheUserCanReadSavedPositions() {
#ifdef Q_OS_WIN
    QSKIP("the folder is private");
#endif
    seedPosition("private.mkv", 300);
    touch(dir.filePath("private.mkv"));
    seedPosition("private.mkv", 300);
    const QFile::Permissions others =
        QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther;
    QVERIFY(QFile::exists(dir.filePath("resume.tsv")));
    QVERIFY(!(QFile::permissions(dir.filePath("resume.tsv")) & others));
  }

  // Large enough to be told apart by what is in it.
  static void writeVideo(const QString& path, char content) {
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QByteArray(200 * 1024, content));
  }
  static std::string bigKey(const QString& name) {
    return chobi::core::ResumeStore::makeKey(name.toStdString(), 200 * 1024);
  }

  void positionFollowsARenamedVideo() {
    const QString before = dir.filePath("before.mkv"), other = dir.filePath("other.mkv");
    writeVideo(before, 'a');
    writeVideo(other, 'b');  // same size
    openAndLoad(before, 3600);
    engine->s.position = 1234;
    openAndLoad(other, 3600);
    waitForBackground();
    QCOMPARE(engine->opened.back().start, 0.0);

    // To another folder and name, which nothing but opening it can find out.
    QDir(dir.path()).mkpath("elsewhere");
    const QString after = dir.filePath("elsewhere/after.mkv");
    QVERIFY(QFile::rename(before, after));
    QCOMPARE(resume->pruneDeletedVideos(), 1);
    QVERIFY(!resume->lookup(bigKey("before.mkv")));
    QVERIFY(resume->unfinished().empty());
    openAndLoad(after, 3600);
    QCOMPARE(engine->opened.back().start, 1234.0);
    QCOMPARE(resume->lookup(bigKey("after.mkv")).value_or(-1), 1234.0);

    // In the same folder: still on the list of unfinished videos.
    engine->s.position = 1300;
    window->openLocation(other);
    waitForBackground();
    QVERIFY(QFile::rename(after, dir.filePath("elsewhere/final.mkv")));
    QCOMPARE(resume->pruneDeletedVideos(), 1);
    QCOMPARE(resume->lookup(bigKey("final.mkv")).value_or(-1), 1300.0);
    QCOMPARE(resume->unfinished().size(), std::size_t{1});
    QCOMPARE(resume->unfinished().front().path, dir.filePath("elsewhere/final.mkv").toStdString());
  }

  void aCopyDoesNotTakeThePositionAway() {
    writeVideo(dir.filePath("one.mkv"), 'c');
    resume->record(bigKey("one.mkv"), dir.filePath("one.mkv"), 700, 3600);
    QVERIFY(QFile::copy(dir.filePath("one.mkv"), dir.filePath("two.mkv")));
    openAndLoad(dir.filePath("two.mkv"), 3600);
    QCOMPARE(engine->opened.back().start, 700.0);
    QCOMPARE(resume->lookup(bigKey("one.mkv")).value_or(-1), 700.0);
    QVERIFY(!resume->lookup(bigKey("two.mkv")));
  }

  void subtitlesInBijoyBecomeReadable() {
    const auto write = [&](const char* name, const char* text) {
      QFile f(dir.filePath(name));
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("1\n00:00:01,000 --> 00:00:04,000\n");
      f.write(text);
    };
    const auto read = [](const std::string& path) {
      QFile f(QString::fromStdString(path));
      return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    };
    const QString bangla = QString::fromUtf8(u8"আমার সোনার বাংলা");
    QDir(dir.path()).mkpath("bijoy");
    touch(dir.filePath("bijoy/Film.mkv"));
    write("bijoy/Film.srt", u8"Avgvi †mvbvi evsjv, Avwg †Zvgvq fv‡jvevwm\n");
    write("bijoy/Film.en.srt", "I love you\n");
    openAndLoad(dir.filePath("bijoy/Film.mkv"));
    const auto& subtitles = engine->opened.back().subtitles;
    QCOMPARE(subtitles.size(), std::size_t{2});
    QCOMPARE(subtitles[0].language, std::string("bn"));  // now known, and what the user prefers
    QVERIFY(subtitles[0].select && !subtitles[1].select);
    QCOMPARE(subtitles[0].title, std::string("Film.srt"));
    QVERIFY(read(subtitles[0].path).contains(bangla));
    QCOMPARE(subtitles[1].path, dir.filePath("bijoy/Film.en.srt").toStdString());  // as it is

    write("late.srt", u8"Avgvi †mvbvi evsjv, Avwg †Zvgvq fv‡jvevwm\n");
    drop(window, {QUrl::fromLocalFile(dir.filePath("late.srt"))});
    QTRY_COMPARE(engine->addedSubtitles.size(), std::size_t{1});
    QVERIFY(read(engine->addedSubtitles[0].path).contains(bangla));
    QCOMPARE(engine->addedSubtitles[0].title, std::string("late.srt"));
    QCOMPARE(engine->addedSubtitles[0].language, std::string("bn"));
  }

  void secondSubtitleLanguageIsRemembered() {
    using chobi::core::Track;
    const auto subtitle = [](std::int64_t id, const char* language, bool selected) {
      Track t;
      t.id = id;
      t.type = chobi::core::TrackType::Subtitle;
      t.language = language;
      t.selected = selected;
      return t;
    };
    AppSettings settings;
    settings.secondSubtitleLanguage = "bn";
    createWindow(settings);
    touch(dir.filePath("second.mkv"));
    engine->t = {subtitle(1, "eng", true), subtitle(2, "ben", false)};
    openAndLoad(dir.filePath("second.mkv"));
    QVERIFY(engine->t[1].secondary);
    AppSettings dialog = window->settings();
    dialog.secondSubtitleLanguage.clear();  // from before the choice was made
    window->applySettings(dialog);
    QCOMPARE(window->settings().secondSubtitleLanguage, QStringLiteral("bn"));
    store->saveSecondSubtitleLanguage("hi");
    QCOMPARE(store->load().secondSubtitleLanguage, QStringLiteral("hi"));
  }

  void frameAndAudioDelayKeysRepeat() {
    const QString video = dir.filePath("frames.mkv");
    touch(video);
    chobi::core::Track picture;
    picture.id = 1;
    picture.selected = true;
    engine->t = {picture, audio(1, "en")};
    openAndLoad(video);
    engine->setPaused(true);
    QTest::keyClick(window, Qt::Key_Period);
    QKeyEvent held(QEvent::KeyPress, Qt::Key_Comma, Qt::NoModifier, ",", true);
    QApplication::sendEvent(window, &held);
    QCOMPARE(engine->steps, (std::vector<int>{1, -1}));
    QTest::keyClick(window, Qt::Key_K);
    QTest::keyClick(window, Qt::Key_K);
    QTest::keyClick(window, Qt::Key_J);
    QCOMPARE(engine->s.audioDelay, 0.05);
    QCOMPARE(window->osdText(), QStringLiteral("Audio 0.05 s later"));
  }

  void unpluggedDriveIsKept() {
    QDir(dir.path()).mkdir("usb");
    const QString video = dir.filePath("usb/film.mkv");
    touch(video);
    resume->record(keyFor("film.mkv"), video, 500, 0);
    QVERIFY(QDir(dir.path()).rename("usb", "usb-unplugged"));  // whole folder vanishes
    QCOMPARE(resume->pruneDeletedVideos(), 0);  // can't tell deleted from unplugged: keep
    QCOMPARE(resume->lookup(keyFor("film.mkv")).value_or(-1), 500.0);
  }

  void videoDeletedWhilePlayingIsNotSaved() {
    const QString video = dir.filePath("playing.mkv");
    touch(video);
    seedPosition("playing.mkv", 100);
    openAndLoad(video, 3600);
    engine->s.position = 900;
    QVERIFY(QFile::remove(video));
    window->close();
    waitForBackground();
    QVERIFY(!resume->lookup(keyFor("playing.mkv")));
  }

  // --- Settings: remember volume ------------------------------------------------------------

  void volumeRememberedAcrossSessions() {
    const QString video = dir.filePath("v.mkv");
    touch(video);
    openAndLoad(video);
    engine->setVolume(86);
    window->close();  // the user clicks X
    waitForBackground();

    const AppSettings next = store->load();
    QCOMPARE(next.volume, 86.0);
    QCOMPARE(next.startupVolume(), 86.0);  // the next session's engine starts at 86
  }

  // --- Remembered audio language ------------------------------------------------------------

  static chobi::core::Track audio(std::int64_t id, const char* language, const char* title = "") {
    chobi::core::Track t;
    t.id = id;
    t.type = chobi::core::TrackType::Audio;
    t.language = language;
    t.title = title;
    t.selected = id == 1;
    return t;
  }

  QString savedLanguage() {
    waitForBackground();
    return store->load().audioLanguage;
  }

  // Picks an entry of the control bar's audio menu, as a click does.
  void pickInAudioMenu(int index) {
    QMenu* menu = nullptr;
    for (QMenu* m : window->findChildren<QMenu*>()) {
      if (m->title() == QStringLiteral("Audio")) menu = m;
    }
    QVERIFY(menu);
    emit menu->aboutToShow();
    QVERIFY(menu->actions().size() > index);
    menu->actions().at(index)->trigger();
  }

  void audioLanguageRememberedAcrossSessions() {
    const QString video = dir.filePath("dual.mkv");
    touch(video);
    engine->t = {audio(1, "eng"), audio(2, "hin"), audio(3, "ben")};
    openAndLoad(video);
    emit engine->tracksChanged();
    QVERIFY(engine->audioLanguage.empty());  // the automatic selection is not a choice
    QVERIFY(savedLanguage().isEmpty());

    QTest::keyClick(window, Qt::Key_A);
    QCOMPARE(engine->audioLanguage, std::string("hi"));  // later files in this session
    QCOMPARE(savedLanguage(), QStringLiteral("hi"));     // on disk before the window closes
    pickInAudioMenu(2);
    QVERIFY(engine->t[2].selected);
    QCOMPARE(engine->audioLanguage, std::string("bn"));
    QCOMPARE(savedLanguage(), QStringLiteral("bn"));

    window->close();
    QCOMPARE(savedLanguage(), QStringLiteral("bn"));
    engine->audioLanguage.clear();
    createWindow(store->load());  // the next session
    QCOMPARE(engine->audioLanguage, std::string("bn"));
  }

  void tracksWithoutALanguageKeepTheRememberedOne() {
    AppSettings s;
    s.audioLanguage = QStringLiteral("hi");
    store->saveAudioLanguage(s.audioLanguage);
    createWindow(s);
    const QString video = dir.filePath("untagged.mkv");
    touch(video);
    engine->t = {audio(1, "eng"), audio(2, "und"), audio(3, ""), audio(4, "eng", "Commentary")};
    openAndLoad(video);
    for (int i : {1, 2, 3}) {
      pickInAudioMenu(i);
      QVERIFY(engine->t[static_cast<std::size_t>(i)].selected);
      QCOMPARE(engine->audioLanguage, std::string("hi"));
      QCOMPARE(savedLanguage(), QStringLiteral("hi"));
    }
  }

  void otherSettingsNeverUndoTheAudioLanguage() {
    // Another window chose Hindi after this one had started; then this one saves its settings.
    SettingsStore(store->filePath()).saveAudioLanguage(QStringLiteral("hi"));
    window->applySettings(AppSettings{});
    window->close();
    QCOMPARE(savedLanguage(), QStringLiteral("hi"));
  }

  void volumeNotRememberedWhenOff() {
    AppSettings s;
    s.rememberVolume = false;
    createWindow(s);
    engine->setVolume(40);
    window->close();
    waitForBackground();
    QCOMPARE(store->load().startupVolume(), 100.0);
  }

  void subtitleSizeRememberedAcrossSessions() {
    AppSettings s;
    s.rememberVolume = false;  // has nothing to do with it
    createWindow(s);
    engine->setSubtitleScale(1.3);
    window->applySettings(s);  // e.g. OK in the settings dialog, opened before the change
    window->close();
    waitForBackground();
    QCOMPARE(store->load().subtitleScale, 1.3);

    createWindow(store->load());
    engine->setSubtitleScale(1.5);
    window->close();
    waitForBackground();
    QCOMPARE(store->load().subtitleScale, 1.5);
  }

  void nightModeRememberedAcrossSessions() {
    AppSettings s;
    s.rememberVolume = false;
    createWindow(s);
    QVERIFY(!engine->s.nightMode);
    engine->setNightMode(true);
    engine->setVolumeBoost(6);
    window->applySettings(s);  // e.g. OK in the settings dialog, opened before the change
    window->close();
    waitForBackground();
    QVERIFY(store->load().nightMode);

    delete engine;
    engine = new FakeEngine;
    delete std::exchange(window, nullptr);
    createWindow(store->load());
    QVERIFY(engine->s.nightMode);
    QCOMPARE(engine->s.volumeBoost, 0.0);  // only until Chobi is closed
    engine->setNightMode(false);
    window->close();
    waitForBackground();
    QVERIFY(!store->load().nightMode);
  }

  void settingsPersistAndClamp() {
    AppSettings s;
    s.subtitleScale = 7;  // out of range
    s.resumePlayback = false;
    s.autoPlayNext = false;
    s.rememberVolume = true;
    s.volume = 140;  // out of range
    store->save(s);
    const AppSettings loaded = store->load();
    QVERIFY(!loaded.resumePlayback);
    QVERIFY(!loaded.autoPlayNext);
    QVERIFY(SettingsStore(dir.filePath("missing.ini")).load().autoPlayNext);  // on by default
    QVERIFY(loaded.rememberVolume);
    QCOMPARE(loaded.volume, 100.0);
    QCOMPARE(loaded.subtitleScale, 2.0);
    QCOMPARE(SettingsStore(dir.filePath("missing.ini")).load().subtitleScale, 1.0);
    QCOMPARE(SettingsStore(dir.filePath("missing.ini")).load().startupVolume(), 100.0);
  }

  void settingsDialogEditsTheOptions() {
    chobi::SettingsDialog dialog(AppSettings{});
    auto* resumeBox = dialog.findChild<QCheckBox*>("resumePlayback");
    auto* volumeBox = dialog.findChild<QCheckBox*>("rememberVolume");
    QVERIFY(resumeBox && volumeBox);
    auto* nextBox = dialog.findChild<QCheckBox*>("autoPlayNext");
    QVERIFY(nextBox && nextBox->isChecked());
    QVERIFY(resumeBox->isChecked() && volumeBox->isChecked());  // all on by default
    resumeBox->setChecked(false);
    nextBox->setChecked(false);
    const AppSettings out = dialog.settings(AppSettings{});
    QVERIFY(!out.resumePlayback);
    QVERIFY(!out.autoPlayNext);
    QVERIFY(out.rememberVolume);

    window->applySettings(out);
    waitForBackground();
    QVERIFY(!store->load().resumePlayback);
  }

  // --- Picture, screenshots and window ------------------------------------------------------

  void openVideo(const QString& name) {
    const QString path = dir.filePath(name);
    touch(path);
    chobi::core::Track t;
    t.id = 1;
    t.selected = true;
    engine->t = {t};
    openAndLoad(path, 7200);
  }

  void withScreenshots(const QString& folder) {
    delete window;
    MainWindow::Services services;
    services.screenshotFolder = folder;
    services.clipFolder = folder;
    window = new MainWindow(engine, new QWidget, services);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
  }

  void screenshotsAreNamedAndNeverOverwritten() {
    const QString folder = dir.filePath("Pictures/Chobi");  // doesn't exist yet
    withScreenshots(folder);
    openVideo(QString::fromUtf8(u8"ছবি 1.mkv"));
    engine->s.position = 754.9;
    for (int i = 0; i < 3; ++i) QTest::keyClick(window, Qt::Key_C);
    QTRY_COMPARE(engine->screenshots.size(), std::size_t{3});
    QStringList names;
    for (const std::string& path : engine->screenshots) {
      const QFileInfo file(QString::fromStdString(path));
      QCOMPARE(file.absolutePath(), QFileInfo(folder).absoluteFilePath());
      QVERIFY(file.exists());  // the name is taken
      names << file.fileName();
    }
    names.sort();
    const QString base = QString::fromUtf8(u8"ছবি 1 00-12-34");
    QCOMPARE(names, QStringList({base + " (2).png", base + " (3).png", base + ".png"}));

    const QString saved = QString::fromStdString(engine->screenshots[0]);
    const QString failed = QString::fromStdString(engine->screenshots[1]);
    emit engine->screenshotFinished(saved, true);
    QVERIFY(window->osdText().contains(QDir::toNativeSeparators(saved)));
    emit engine->screenshotFinished(failed, false);
    QCOMPARE(window->osdText(), QStringLiteral("Could not save the screenshot"));
    waitForBackground();
    QVERIFY(QFile::exists(saved));
    QVERIFY(!QFile::exists(failed));  // no empty file left behind
  }

  // C pressed quickly, before the folder exists.
  void screenshotsAtTheSameMomentAllGetAFile() {
    for (int round = 0; round < 200; ++round) {
      const QString folder = dir.filePath(QStringLiteral("%1/Pictures/Chobi").arg(round));
      QThreadPool pool;
      pool.setMaxThreadCount(4);
      QSemaphore ready, go;
      std::atomic<int> made{0};
      for (int i = 0; i < 4; ++i) {
        pool.start([&] {
          ready.release();
          go.acquire();
          if (!chobi::createScreenshotFile(folder, "Film", 1).isEmpty()) ++made;
        });
      }
      ready.acquire(4);
      go.release(4);
      pool.waitForDone();
      QCOMPARE(made.load(), 4);
      QCOMPARE(QDir(folder).entryList(QDir::Files).size(), 4);
    }
  }

  void clipsAreSavedInTheBackground() {
    withScreenshots(dir.filePath("Videos/Chobi"));
    openVideo("Film.mkv");
    QTest::keyClick(window, Qt::Key_V);
    QVERIFY(window->osdText().startsWith("Press L"));
    engine->setLoop(600, 660);
    QTest::keyClick(window, Qt::Key_V);
    QCOMPARE(window->osdText(), QStringLiteral("Saving the clip: 0%"));
    QTest::keyClick(window, Qt::Key_V);  // no second one
    QTRY_COMPARE(engine->clips.size(), std::size_t{1});
    QCOMPARE(engine->clips[0].start, 600.0);
    QCOMPARE(engine->clips[0].end, 660.0);
    const QString path = QString::fromStdString(engine->clips[0].path);
    QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("Film 00-10-00 to 00-11-00.mp4"));
    QVERIFY(QFile::exists(path));

    emit engine->clipProgress(0.456);
    QCOMPARE(window->osdText(), QStringLiteral("Saving the clip: 45%"));
    QTest::keyClick(window, Qt::Key_M);  // another message isn't pushed away
    const QString other = window->osdText();
    emit engine->clipProgress(0.5);
    QCOMPARE(window->osdText(), other);
    QTest::keyClick(window, Qt::Key_V);
    QCOMPARE(window->osdText(), QStringLiteral("Saving the clip: 50%"));
    emit engine->clipFinished(path, true);
    QVERIFY(window->osdText().contains(QDir::toNativeSeparators(path)));
    waitForBackground();
    QVERIFY(QFile::exists(path));

    QTest::keyClick(window, Qt::Key_V);  // the section is still there
    QTRY_COMPARE(engine->clips.size(), std::size_t{2});
    const QString failed = QString::fromStdString(engine->clips[1].path);
    QVERIFY(failed != path);
    emit engine->clipFinished(failed, false);
    QCOMPARE(window->osdText(), QStringLiteral("Could not save the clip"));
    waitForBackground();
    QVERIFY(!QFile::exists(failed));
  }

  void clipOfAVideoThatIsGoneLeavesNoFile() {
    const QString folder = dir.filePath("Clips");
    withScreenshots(folder);
    openVideo("a.mkv");
    engine->setLoop(1, 5);
    QTest::keyClick(window, Qt::Key_V);
    window->openLocation(dir.filePath("a.mkv"));
    QTRY_VERIFY(!window->isSavingClip());
    waitForBackground();
    QVERIFY(engine->clips.empty());
    QVERIFY(QDir(folder).isEmpty());
  }

  void screenshotTitles() {
    using chobi::screenshotTitle;
    QCOMPARE(screenshotTitle("/films/My.Film.2024.mkv", true, "Other"), std::string("My.Film.2024"));
    const QString url = "https://me:secret@host.net/a/My%20clip.mp4?token=123";
    QCOMPARE(screenshotTitle(url, false, "A talk"), std::string("A talk"));
    // mpv's title for a stream that has none
    QCOMPARE(screenshotTitle(url, false, "My clip.mp4?token=123"), std::string("My clip"));
    QCOMPARE(screenshotTitle(url, false, "My%20clip.mp4?token=123"), std::string("My clip"));
    QCOMPARE(screenshotTitle(url, false, ""), std::string("My clip"));
    QCOMPARE(screenshotTitle("https://me:secret@host.net/", false, ""), std::string("host.net"));
  }

  void screenshotSaysWhenTheFolderCannotBeMade() {
    touch(dir.filePath("a-file"));
    withScreenshots(dir.filePath("a-file/Chobi"));
    openVideo("shot.mkv");
    QTest::keyClick(window, Qt::Key_C);
    QTRY_COMPARE(window->osdText(), QStringLiteral("Could not save the screenshot"));
    QVERIFY(engine->screenshots.empty());
  }

  void screenshotOfAClosedWindowLeavesNoFile() {
    const QString folder = dir.filePath("closed");
    withScreenshots(folder);
    openVideo("closed.mkv");
    QTest::keyClick(window, Qt::Key_C);
    // The name is taken, but the window only hears of it once events are handled.
    QVERIFY(chobi::background::pictures().waitForDone(5000));
    QCOMPARE(QDir(folder).entryList(QDir::Files).size(), 1);
    delete window;
    window = nullptr;
    QCoreApplication::sendPostedEvents();
    waitForBackground();
    QVERIFY(QDir(folder).entryList(QDir::Files).isEmpty());
    QVERIFY(engine->screenshots.empty());
  }

  void nextEpisodeNoticeFitsTheSmallestMiniPlayer() {
    const QStringList v = makeFolder("small", {"Show S01E01.mkv", "Show S01E02.mkv"});
    openAndLoad(v[0]);
    window->setMiniPlayer(true);
    window->resize(chobi::core::kMiniMinWidth, chobi::core::kMiniMinHeight);
    endAndListFolder();
    const auto* bar = window->findChild<chobi::NextEpisodeBar*>();
    QTRY_VERIFY(bar->isVisible());
    QVERIFY(window->rect().contains(bar->geometry()));
  }

  void alwaysOnTopKeepsTheNativeWindow() {
    const WId id = window->winId();
    QTest::keyClick(window, Qt::Key_T);
    QVERIFY(window->isAlwaysOnTop());
    QCOMPARE(window->osdText(), QStringLiteral("Always on top"));
    QVERIFY(window->isVisible());
    QCOMPARE(window->internalWinId(), id);
    if (QGuiApplication::platformName() == "offscreen") {
      QVERIFY(window->windowHandle()->flags().testFlag(Qt::WindowStaysOnTopHint));
    }
    QTest::keyClick(window, Qt::Key_T);
    QVERIFY(!window->isAlwaysOnTop());
    QVERIFY(!window->windowHandle()->flags().testFlag(Qt::WindowStaysOnTopHint));
  }

  void miniPlayerComesAndGoes_data() {
    QTest::addColumn<QString>("before");
    QTest::addColumn<int>("key");  // 0: double-click
    QTest::newRow("window, I") << "normal" << int(Qt::Key_I);
    QTest::newRow("maximized, F") << "maximized" << int(Qt::Key_F);
    QTest::newRow("fullscreen, double-click") << "fullscreen" << 0;
    QTest::newRow("fullscreen from maximized, I") << "both" << int(Qt::Key_I);
  }

  void miniPlayerComesAndGoes() {
    QFETCH(QString, before);
    QFETCH(int, key);
    openVideo("mini.mkv");
    engine->aspect = 2.0;
    window->setGeometry(20, 30, 640, 400);
    const bool maximized = before == "maximized" || before == "both";
    const bool fullscreen = before == "fullscreen" || before == "both";
    if (maximized) window->showMaximized();
    QTRY_COMPARE(window->isMaximized(), maximized);
    window->setFullscreen(fullscreen);
    QTRY_COMPARE(window->isFullscreen(), fullscreen);
    const WId id = window->winId();

    QTest::keyClick(window, Qt::Key_I);
    QVERIFY(window->isMiniPlayer() && window->isAlwaysOnTop());
    QTRY_VERIFY(!window->isFullScreen() && !window->isMaximized());
    const QRect screen = window->screen()->availableGeometry();
    QTRY_VERIFY(window->width() < screen.width() * 0.6);
    QVERIFY(qAbs(double(window->width()) / window->height() - 2) < 0.03);
    QVERIFY(screen.contains(window->frameGeometry()));
    QVERIFY(screen.right() - window->frameGeometry().right() < 40);
    QVERIFY(screen.bottom() - window->frameGeometry().bottom() < 40);
    auto* bar = window->findChild<chobi::ControlsBar*>();
    QTRY_VERIFY(window->rect().contains(bar->geometry()));
    QVERIFY(bar->height() < 50);
    QVERIFY(!window->titleBarVisible());

    if (key) {
      QTest::keyClick(window, Qt::Key(key));
    } else {
      QTest::mouseDClick(window, Qt::LeftButton, {}, QPoint(30, 30));
    }
    QVERIFY(!window->isMiniPlayer() && !window->isAlwaysOnTop());
    QTRY_COMPARE(window->isFullscreen(), fullscreen);
    QTRY_COMPARE(window->titleBarVisible(), fullscreen);
    if (fullscreen) window->setFullscreen(false);
    QTRY_COMPARE(window->isMaximized(), maximized);
    if (maximized) window->showNormal();
    QTRY_COMPARE(window->geometry(), QRect(20, 30, 640, 400));
    QCOMPARE(window->minimumSize(), QSize(360, 220));
    QCOMPARE(window->internalWinId(), id);
  }

  void miniPlayerTakesTheShapeOfTheNextVideo() {
    openVideo("wide.mkv");
    engine->aspect = 16.0 / 9;
    window->setAlwaysOnTop(true);
    window->setMiniPlayer(true);
    const QRect wide = window->geometry();
    engine->aspect = 1.78;  // the same, in whole pixels
    emit engine->videoAspectChanged();
    QCOMPARE(window->geometry(), wide);
    engine->aspect = 0;  // between two videos
    emit engine->videoAspectChanged();
    QCOMPARE(window->geometry(), wide);
    engine->aspect = 0.5625;
    emit engine->videoAspectChanged();
    QVERIFY(window->height() > window->width());
    QCOMPARE(window->geometry().right(), wide.right());

    // While minimized it can't change; it does when it comes back.
    window->minimize();
    engine->aspect = 16.0 / 9;
    emit engine->videoAspectChanged();
    window->openFromAnotherLaunch({}, {});
    QTRY_VERIFY(window->width() > window->height());
    QVERIFY(window->isMiniPlayer());

    window->setMiniPlayer(false);
    QVERIFY(window->isAlwaysOnTop());  // as before
    engine->aspect = 1;
    const QRect home = window->geometry();
    emit engine->videoAspectChanged();
    QCOMPARE(window->geometry(), home);
  }

  void maximizingTheMiniPlayerLeavesIt() {
    openVideo("max.mkv");
    window->setGeometry(20, 30, 640, 400);
    window->setMiniPlayer(true);
    window->showMaximized();
    QTRY_VERIFY(!window->isMiniPlayer());
    QTRY_VERIFY(window->isMaximized());
    window->showNormal();
    QTRY_COMPARE(window->geometry(), QRect(20, 30, 640, 400));
  }

  void screenStaysOnUntilTheNextEpisodeStarts() {
    using chobi::core::Awake;
    FakeWakeLock lock;
    delete window;
    window = new MainWindow(engine, new QWidget,
                            {nullptr, nullptr, AppSettings{}, {}, nullptr, nullptr, &lock, 300});
    window->show();
    const QString video = dir.filePath("awake.mp4");
    touch(video);
    openAndLoad(video);
    engine->s.eofReached = true;  // the video ends, then the next one opens
    emit engine->eofReachedChanged(true);
    QTest::qWait(50);
    QVERIFY(lock.held == Awake::Display);
    engine->s.eofReached = false;
    emit engine->eofReachedChanged(false);
    QTest::qWait(500);
    QVERIFY(lock.held == Awake::Display);  // the release was called off
    engine->setPaused(true);
    QVERIFY(lock.held == Awake::Display);
    QTRY_VERIFY(lock.held == Awake::No);
    delete window;  // before the lock it uses
    window = nullptr;
  }

  void keepsTheScreenOnOnlyWhilePlaying() {
    using chobi::core::Awake;
    FakeWakeLock lock;
    delete window;
    window = new MainWindow(engine, new QWidget,
                            {nullptr, nullptr, AppSettings{}, {}, nullptr, nullptr, &lock, 1});
    window->show();
    QTRY_VERIFY(lock.held == Awake::No);

    const QString video = dir.filePath("awake.mp4");
    touch(video);
    openAndLoad(video);
    QVERIFY(lock.held == Awake::Display);
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(lock.held == Awake::No);
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(lock.held == Awake::Display);

    QTest::keyClick(window, Qt::Key_Backspace);  // pauses and minimizes
    QVERIFY(engine->s.paused);
    QTRY_VERIFY(lock.held == Awake::No);
    engine->setPaused(false);
    QVERIFY(lock.held == Awake::Display);

    engine->s.eofReached = true;
    emit engine->eofReachedChanged(true);
    QTRY_VERIFY(lock.held == Awake::No);
    engine->s.eofReached = false;  // seeking back from the end
    emit engine->eofReachedChanged(false);
    QVERIFY(lock.held == Awake::Display);

    chobi::core::Track sound;
    sound.id = 1;
    sound.type = chobi::core::TrackType::Audio;
    sound.selected = true;
    engine->t = {sound};
    emit engine->tracksChanged();
    QVERIFY(lock.held == Awake::System);
    engine->t.clear();
    emit engine->tracksChanged();
    QVERIFY(lock.held == Awake::Display);

    // A missing file stops the video that was playing.
    QSignalSpy probed(window, &MainWindow::probeFinished);
    window->openLocation(dir.filePath("not-there.mp4"));
    QVERIFY(probed.wait(5000));
    QTRY_VERIFY(lock.held == Awake::No);

    openAndLoad(video);
    QVERIFY(lock.held == Awake::Display);
    engine->s.loaded = false;  // as MpvEngine reports a broken file
    emit engine->fileEnded();
    emit engine->fileFailed("broken");
    QTRY_VERIFY(lock.held == Awake::No);

    openAndLoad(video);
    QVERIFY(lock.held == Awake::Display);
    window->close();
    delete window;
    window = nullptr;
    QTRY_VERIFY(lock.held == Awake::No);
  }
};

QTEST_MAIN(MainWindowTest)
#include "test_main_window.moc"
