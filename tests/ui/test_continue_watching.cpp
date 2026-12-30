// SPDX-License-Identifier: GPL-3.0-or-later
// "Continue watching" on the start screen: what is listed and when, opening and forgetting by
// mouse, the setting, and that the list never gets in the way of anything else.
#include <QtTest>

#include <QAbstractButton>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QMimeData>
#include <QPushButton>
#include <QScopeGuard>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QToolButton>

#include <algorithm>
#include <memory>

#include "FakeEngine.h"
#include "WaitForBackground.h"
#include "app/ContinueList.h"
#include "app/ControlsBar.h"
#include "app/MainWindow.h"
#include "app/ResumeService.h"
#include "app/Settings.h"
#include "app/SettingsDialog.h"
#include "app/StageView.h"
#include "app/Theme.h"
#include "app/TitleBar.h"
#include "app/UnfinishedVideos.h"
#include "app/UpdateBar.h"
#include "app/Updater.h"

using chobi::AppSettings;
using chobi::ContinueList;
using chobi::MainWindow;
using chobi::ResumeService;
using chobi::SettingsStore;

class ContinueWatchingTest : public QObject {
  Q_OBJECT

  std::unique_ptr<QTemporaryDir> dir;
  FakeEngine* engine = nullptr;
  MainWindow* window = nullptr;
  std::shared_ptr<ResumeService> resume;
  std::shared_ptr<SettingsStore> store;
  std::int64_t clock = 0;

  QString path(const QString& name) const { return dir->filePath(name); }
  static std::string keyFor(const QString& name) {
    return chobi::core::ResumeStore::makeKey(QFileInfo(name).fileName().toStdString(), 1);
  }

  // A one-byte video that was watched up to `position`, a minute after the one before.
  void watched(const QString& name, double position = 600, double duration = 3600) {
    QDir().mkpath(QFileInfo(path(name)).absolutePath());
    QFile file(path(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
    file.close();
    clock += 60;
    resume->record(keyFor(name), path(name), position, duration);
  }

  void createWindow(const AppSettings& settings = {}, chobi::Updater* updater = nullptr) {
    window = new MainWindow(engine, new QWidget, {resume, store, settings, {"en"}, updater});
    window->show();
  }

  ContinueList* list() const { return window->findChild<ContinueList*>(); }

  QList<QAbstractButton*> rows() const {
    QList<QAbstractButton*> out;
    if (!list()->isVisible()) return out;
    for (auto* row : list()->findChildren<QAbstractButton*>("continueRow")) {
      if (row->isVisible()) out << row;
    }
    std::sort(out.begin(), out.end(), [](auto* a, auto* b) { return a->y() < b->y(); });
    return out;
  }

  QStringList names() const {
    QStringList out;
    for (QAbstractButton* row : rows()) out << row->accessibleName().section(", ", 0, 0);
    return out;
  }

  static QAbstractButton* forgetButton(QAbstractButton* row) {
    return row->findChild<QAbstractButton*>("continueForget");
  }

  // Through the window system, so that what lies on top counts.
  QPoint inWindow(QWidget* w) const { return w->mapTo(window, w->rect().center()); }
  void click(QWidget* w, QPoint offset = {}) {
    QTest::mouseClick(window->windowHandle(), Qt::LeftButton, {}, inWindow(w) + offset);
  }

  // Everything the window started is done and has arrived.
  void settle() {
    for (int i = 0; i < 3; ++i) {
      waitForBackground();
      QCoreApplication::sendPostedEvents();
      QTest::qWait(1);
    }
  }

 private slots:
  void initTestCase() { chobi::theme::apply(*qApp); }

  void init() {
    dir = std::make_unique<QTemporaryDir>();
    engine = new FakeEngine;
    clock = 1'800'000'000;
    resume = std::make_shared<ResumeService>(path("resume.tsv"), [this] { return clock; });
    store = std::make_shared<SettingsStore>(path("settings.ini"));
  }

  void cleanup() {
    delete window;
    window = nullptr;
    delete engine;
    waitForBackground();
  }

  void listsTheNewestFirst() {
    watched("One.mkv", 600, 3600);
    watched("sub/ছবি দেখা.mp4", 1800, 5532);
    watched("Unknown.length.mkv", 700, 0);
    createWindow();
    QTRY_COMPARE(names(), QStringList({"Unknown.length", "ছবি দেখা", "One"}));
    QCOMPARE(rows()[0]->accessibleName(), QStringLiteral("Unknown.length"));
    QCOMPARE(rows()[1]->accessibleName(), QStringLiteral("ছবি দেখা, 1:02:12 left"));
    QCOMPARE(forgetButton(rows()[2])->accessibleName(), QStringLiteral("Forget One"));
    QVERIFY(engine->opened.empty());
    QVERIFY(window->centerText().isEmpty());
  }

  void nothingWatchedNothingShown() {
    createWindow();
    settle();
    QVERIFY(!list()->isVisible());
  }

  void showsAtMostFive() {
    for (int i = 0; i < 20; ++i) watched(QStringLiteral("Video %1.mkv").arg(i));
    createWindow();
    window->resize(1600, 1000);
    QTRY_COMPARE(names(), QStringList({"Video 19", "Video 18", "Video 17", "Video 16", "Video 15"}));
    click(forgetButton(rows()[1]));  // the next one moves up
    QTRY_COMPARE(names(), QStringList({"Video 19", "Video 17", "Video 16", "Video 15", "Video 14"}));
  }

  void missingVideosAreLeftOutButKept() {
    watched("deleted.mkv");
    watched("replaced.mkv");
    watched("usb/unplugged.mkv");
    watched("there.mkv");
    QVERIFY(QFile::remove(path("deleted.mkv")));
    QFile other(path("replaced.mkv"));
    QVERIFY(other.open(QIODevice::WriteOnly));
    other.write("something else");
    other.close();
    QVERIFY(QDir(path("usb")).removeRecursively());
    createWindow();
    QTRY_COMPARE(names(), QStringList({"there"}));
    settle();
    QVERIFY(resume->lookup(keyFor("unplugged.mkv")));  // it may come back
  }

  void clickContinuesWhereItStopped() {
    watched("Other.mkv", 100);
    watched("Film.mkv", 754);
    createWindow();
    QTRY_COMPARE(rows().size(), 2);
    QSignalSpy probed(window, &MainWindow::probeFinished);
    click(rows()[0], {-40, 0});
    QVERIFY(!list()->isVisible());  // at once
    QTRY_COMPARE(probed.size(), 1);  // wait() would miss one that came during the click
    QCOMPARE(QString::fromStdString(engine->opened.back().location), path("Film.mkv"));
    QCOMPARE(engine->opened.back().start, 754.0);
    engine->finishLoading(3600);
    settle();
    QVERIFY(!list()->isVisible());
    QCOMPARE(resume->lookup(keyFor("Film.mkv")).value_or(-1), 754.0);
  }

  // The second click must neither toggle fullscreen nor hit the row that moved up.
  void doubleClicksCountOnce() {
    for (const char* name : {"G.mkv", "F.mkv", "E.mkv", "D.mkv", "C.mkv", "B.mkv", "A.mkv"}) {
      watched(name);
    }
    createWindow();
    QTRY_COMPARE(rows().size(), 5);
    QAbstractButton* x = forgetButton(rows()[0]);
    QTest::mouseDClick(window->windowHandle(), Qt::LeftButton, {}, inWindow(x));
    settle();
    QCOMPARE(names(), QStringList({"B", "C", "D", "E", "F"}));
    QVERIFY(engine->opened.empty());
    QTest::qWait(QApplication::doubleClickInterval());  // or the next one belongs to these
    QTest::mouseDClick(window->windowHandle(), Qt::LeftButton, {}, inWindow(rows()[0]));
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    QVERIFY(!window->isFullscreen());
    QTest::qWait(QApplication::doubleClickInterval());
    QTest::mouseDClick(window->windowHandle(), Qt::LeftButton, {}, {300, 150});
    QTRY_VERIFY(window->isFullscreen());  // as always
  }

  void removingForgetsOnlyThatVideo() {
    watched("Keep.mkv", 300);
    watched("Drop.mkv", 400);
    createWindow();
    QTRY_COMPARE(rows().size(), 2);
    click(forgetButton(rows()[0]));
    QTRY_COMPARE(names(), QStringList({"Keep"}));
    settle();
    QVERIFY(!resume->lookup(keyFor("Drop.mkv")));
    ResumeService saved(path("resume.tsv"), [this] { return clock; });  // on disk too
    QVERIFY(!saved.lookup(keyFor("Drop.mkv")));
    QCOMPARE(saved.lookup(keyFor("Keep.mkv")).value_or(-1), 300.0);
    QVERIFY(engine->opened.empty());
    QTest::qWait(QApplication::doubleClickInterval());
    click(forgetButton(rows()[0]));
    QTRY_VERIFY(!list()->isVisible());
  }

  void forgettingEverythingEmptiesTheListAtOnce() {
    watched("Film.mkv");
    createWindow();
    QTRY_COMPARE(rows().size(), 1);
    bool emptied = false;
    QTimer::singleShot(0, this, [&] {
      auto* dialog = window->findChild<chobi::SettingsDialog*>();
      QVERIFY(dialog);
      dialog->findChild<QPushButton*>("forgetPositions")->click();
      emptied = !list()->isVisible();
      dialog->accept();
    });
    window->openSettings();
    QVERIFY(emptied);
    settle();
    QVERIFY(!list()->isVisible());
    QVERIFY(!resume->lookup(keyFor("Film.mkv")));
  }

  void settingsDecideWhetherItIsShown() {
    watched("Film.mkv");
    AppSettings settings;
    settings.showUnfinished = false;
    createWindow(settings);
    settle();
    QVERIFY(!list()->isVisible());
    settings.showUnfinished = true;
    window->applySettings(settings);
    QTRY_COMPARE(names(), QStringList({"Film"}));
    settings.resumePlayback = false;
    window->applySettings(settings);
    QVERIFY(!list()->isVisible());
    settle();
    QVERIFY(!list()->isVisible());
    QVERIFY(resume->lookup(keyFor("Film.mkv")));  // hidden, not forgotten
  }

  void settingIsSavedAndInTheDialog() {
    QVERIFY(store->load().showUnfinished);  // on by default
    AppSettings settings;
    settings.showUnfinished = false;
    store->save(settings);
    QVERIFY(!store->load().showUnfinished);

    chobi::SettingsDialog dialog(AppSettings{});
    auto* resumeBox = dialog.findChild<QCheckBox*>("resumePlayback");
    auto* box = dialog.findChild<QCheckBox*>("showUnfinished");
    QVERIFY(box && box->isChecked() && box->isEnabled());
    resumeBox->setChecked(false);
    QVERIFY(!box->isEnabled());
    QVERIFY(dialog.settings({}).showUnfinished);  // still wanted when resume is on again
    resumeBox->setChecked(true);
    box->setChecked(false);
    QVERIFY(!dialog.settings({}).showUnfinished);
  }

  void nothingFlashesUpWhenAVideoIsGiven() {
    watched("Film.mkv");
    watched("Other.mkv");
    struct Watcher : QObject {
      bool shown = false;
      bool eventFilter(QObject*, QEvent* e) override {
        shown = shown || e->type() == QEvent::Show;
        return false;
      }
    } watcher;
    createWindow();
    list()->installEventFilter(&watcher);
    window->openLocation(path("Film.mkv"));
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    engine->finishLoading(3600);
    settle();
    QVERIFY(!watcher.shown);
  }

  // All of the threads that look for videos hang on a drive that is offline.
  void aStuckDriveHoldsNothingUp() {
    watched("Film.mkv");
    watched("Other/Film 2.mkv");
    QThreadPool& pool = chobi::background::checks();
    const int threads = pool.maxThreadCount();
    pool.setMaxThreadCount(1);
    QSemaphore drive;
    const auto online = qScopeGuard([&] {
      drive.release();
      waitForBackground();
      pool.setMaxThreadCount(threads);
    });
    pool.start([&drive] { drive.acquire(); });
    QElapsedTimer t;
    t.start();
    createWindow();
    chobi::background::saves().waitForDone();
    QTest::qWait(50);
    QVERIFY(!list()->isVisible());
    window->openLocation(path("Film.mkv"));
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    window->close();
    delete window;
    window = nullptr;
    const qint64 took = t.elapsed();
    QVERIFY2(took < 5000, qPrintable(QString::number(took)));
  }

  void aStuckFolderDoesNotHideTheOthers() {
    watched("a/Local.mkv");
    watched("nas/Offline.mkv");  // newer, so it is asked for first
    watched("b/Local 2.mkv");
    QSemaphore drive;
    const auto online = qScopeGuard([&] {
      drive.release(10);
      waitForBackground();
    });
    chobi::UnfinishedVideos videos(nullptr, [&drive](const QString& folder) {
      if (folder.endsWith("nas")) drive.acquire();
      return true;
    });
    const auto keys = [&] {
      std::vector<std::string> out;
      for (const auto& v : videos.videos()) out.push_back(v.key);
      return out;
    };
    QSignalSpy changed(&videos, &chobi::UnfinishedVideos::changed);
    videos.load(resume);
    QTRY_COMPARE(keys(), std::vector<std::string>({keyFor("Local 2.mkv"), keyFor("Local.mkv")}));
    videos.remove(keyFor("Local 2.mkv"));
    drive.release();  // only slow: the drive had to start up
    QTRY_COMPARE(keys(), std::vector<std::string>({keyFor("Offline.mkv"), keyFor("Local.mkv")}));

    // Given up while it is stuck: the answer goes nowhere.
    videos.load(resume);
    chobi::background::saves().waitForDone();
    QTest::qWait(20);
    videos.clear();
    changed.clear();
    drive.release(10);
    settle();
    QVERIFY(videos.videos().empty());
    QCOMPARE(changed.size(), 0);
  }

  void anErrorComesFirst() {
    for (int i = 0; i < 6; ++i) watched(QStringLiteral("Video %1.mkv").arg(i));
    createWindow();
    window->resize(960, 540);
    QTRY_COMPARE(rows().size(), 5);
    QVERIFY(QFile::remove(path("Video 5.mkv")));
    click(rows()[0], {-40, 0});
    QTRY_VERIFY(window->centerText().contains(QStringLiteral("File not found")));
    // Below the message, without the video that turned out to be gone.
    QTRY_VERIFY(!rows().isEmpty());
    QCOMPARE(names().first(), QStringLiteral("Video 4"));
    QVERIFY(list()->y() >= chobi::StageView::kErrorHeight);
    QVERIFY(list()->geometry().bottom() < window->findChild<chobi::ControlsBar*>()->y());
    window->resize(window->minimumSize());  // no room for both
    QVERIFY(!list()->isVisible());
    window->resize(960, 540);
    QVERIFY(list()->isVisible());
    QTest::qWait(QApplication::doubleClickInterval());
    click(rows()[0], {-40, 0});
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    QVERIFY(!list()->isVisible());
  }

  void fitsEveryWindow() {
    for (int i = 0; i < 4; ++i) {
      watched(QStringLiteral("A.Rather.Long.Show.Name.S01E0%1.The.One.With.The.Long.Title.1080p.mkv")
                  .arg(i));
      watched(QStringLiteral("একটি অনেক বড় নামের বাংলা ছায়াছবি যার নাম শেষ হয় না %1.mkv").arg(i));
    }
    createWindow();
    QTRY_VERIFY(!rows().isEmpty());
    const auto* controls = window->findChild<chobi::ControlsBar*>();
    const auto* title = window->findChild<chobi::TitleBar*>();
    const auto check = [&](const QSize& size) {
      window->resize(size);
      const QString where = QStringLiteral("%1x%2").arg(size.width()).arg(size.height());
      QVERIFY2(!rows().isEmpty(), qPrintable(where));
      QVERIFY2(window->rect().contains(list()->geometry()), qPrintable(where));
      QVERIFY2(list()->geometry().bottom() < controls->y(), qPrintable(where));
      int bottom = 0;
      for (QAbstractButton* row : rows()) {
        QVERIFY2(list()->rect().contains(row->geometry()) && row->y() >= bottom, qPrintable(where));
        bottom = row->geometry().bottom();
        QVERIFY(row->rect().contains(forgetButton(row)->geometry()));
      }
    };
    for (int height = 220; height <= 700; height += 7) check({360 + 2 * (height - 220), height});
    check({1900, 1000});
    QCOMPARE(rows().size(), 5);
    check({360, 700});
    QCOMPARE(rows().size(), 5);
    check(window->minimumSize());
    QCOMPARE(rows().size(), 1);

    QTest::keyClick(window, Qt::Key_F);
    QTRY_VERIFY(window->isFullscreen() && window->titleBarVisible());
    QTRY_VERIFY(!list()->geometry().intersects(title->geometry()));
  }

  void staysClearOfTheUpdateBar() {
    for (int i = 0; i < 6; ++i) watched(QStringLiteral("Video %1.mkv").arg(i));
    chobi::Updater::Config config;
    config.currentVersion = QStringLiteral("0.1.0");
    config.kind = chobi::Updater::InstallKind::Manual;
    chobi::Updater updater(config);
    AppSettings settings;
    settings.checkForUpdates = false;
    createWindow(settings, &updater);
    QTRY_VERIFY(!rows().isEmpty());
    auto* bar = window->findChild<chobi::UpdateBar*>();
    bar->showAvailable(QStringLiteral("9.9.9"), true);
    for (const QSize& size : {QSize(960, 540), QSize(500, 340), QSize(360, 220)}) {
      window->resize(size);
      QVERIFY(!list()->isVisible() || list()->y() > bar->geometry().bottom());
      QVERIFY(!list()->isVisible() ||
              list()->geometry().bottom() < window->findChild<chobi::ControlsBar*>()->y());
    }
    bar->hide();
    QVERIFY(!rows().isEmpty());
  }

  void wheelKeysAndDropsStillWork() {
    watched("Film.mkv");
    watched("Dropped.mkv");
    createWindow();
    QTRY_COMPARE(rows().size(), 2);
    engine->s.volume = 50;
    QTest::wheelEvent(window->windowHandle(), inWindow(rows()[0]), QPoint(0, 120));
    QTRY_COMPARE(engine->s.volume, 55.0);
    QVERIFY(!rows()[0]->hasFocus());
    QTest::keyClick(window->windowHandle(), Qt::Key_Down);
    QTRY_COMPARE(engine->s.volume, 50.0);

    // Qt hands a drop to the first widget from here up that wants it: the window.
    for (QWidget* w = rows()[0]; w != window; w = w->parentWidget()) QVERIFY(!w->acceptDrops());
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(path("Dropped.mkv"))});
    QDragEnterEvent enter(inWindow(rows()[0]), Qt::CopyAction, &mime, Qt::LeftButton,
                          Qt::NoModifier);
    QApplication::sendEvent(window, &enter);
    QDropEvent drop(inWindow(rows()[0]), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window, &drop);
    QVERIFY(!list()->isVisible());
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
  }

  void rowsLightUpUnderTheMouse() {
    watched("Film.mkv");
    createWindow();
    QTRY_COMPARE(rows().size(), 1);
    QAbstractButton* row = rows()[0];
    QTest::mouseMove(window->windowHandle(), QPoint(3, 3));
    QTRY_VERIFY(!row->underMouse());
    const QImage before = row->grab().toImage();
    QTest::mouseMove(window->windowHandle(), inWindow(row));
    QTRY_VERIFY(row->underMouse());
    QVERIFY(row->grab().toImage() != before);
  }

  // Closed right after opening, before the engine says where it is.
  void closingWhileItOpensKeepsThePosition() {
    watched("Film.mkv", 754);
    createWindow();
    window->openLocation(path("Film.mkv"));
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    engine->finishLoading(3600);
    window->close();
    QCOMPARE(resume->lookup(keyFor("Film.mkv")).value_or(-1), 754.0);
  }

  void goingBackToTheStartForgetsThePosition() {
    watched("Film.mkv", 754);
    createWindow();
    window->openLocation(path("Film.mkv"));
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    engine->finishLoading(3600);
    engine->seekAbsolute(754, true);
    engine->seekAbsolute(0, true);
    window->close();
    QVERIFY(!resume->lookup(keyFor("Film.mkv")));
  }

  void theVideoBeforeFailingIsNoErrorOfTheNext() {
    watched("Film.mkv");
    createWindow();
    window->openLocation(path("Film.mkv"));
    emit engine->fileFailed(QStringLiteral("old one"));
    QCOMPARE(window->centerText(), QString());
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    QVERIFY(!list()->isVisible());
  }


  // A plays on while B is looked up and opened. Until B is open, what the engine says is about A.
  void skippingAVideoKeepsItsPosition() {
    watched("A.mkv", 100);
    watched("B.mkv", 754);
    createWindow();
    window->openLocation(path("A.mkv"));
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    engine->finishLoading(3600);
    engine->seekAbsolute(200, true);
    window->openLocation(path("B.mkv"));
    engine->seekAbsolute(201, true);
    QTRY_COMPARE(engine->opened.size(), std::size_t{2});
    engine->seekAbsolute(202, true);
    window->openLocation(path("A.mkv"));  // B was never seen
    QTRY_COMPARE(engine->opened.size(), std::size_t{3});
    waitForBackground();
    QCOMPARE(resume->lookup(keyFor("B.mkv")).value_or(-1), 754.0);

    // Closed when B is open but hasn't said where it is.
    window->openLocation(path("B.mkv"));
    engine->seekAbsolute(203, true);
    QTRY_COMPARE(engine->opened.size(), std::size_t{4});
    engine->s.loaded = false;
    engine->s.position = 0;
    emit engine->fileEnded();
    emit engine->fileStarted();
    emit engine->positionChanged(0);
    engine->finishLoading(3600);
    window->close();
    QCOMPARE(resume->lookup(keyFor("B.mkv")).value_or(-1), 754.0);
  }

  // A slow drive answers while the mouse is down: the click still means the video it went down on.
  void rowsMovingUnderTheMouse() {
    watched("Old.mkv");
    watched("New.mkv");
    createWindow();
    QTRY_COMPARE(rows().size(), 2);
    QWidget* first = rows().first();
    const QPoint on(20, first->height() / 2);
    QTest::mousePress(first, Qt::LeftButton, Qt::NoModifier, on);
    list()->setVideos({{keyFor("Other.mkv"), path("Other.mkv").toStdString(), 50, 0, 100, {}}});
    QTest::mouseRelease(first, Qt::LeftButton, Qt::NoModifier, on);
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    QCOMPARE(engine->opened.back().location, path("New.mkv").toStdString());
  }

  // On a slow drive the bars are gone in fullscreen before the next episode is found.
  void theCountdownBringsTheBarsBack() {
    watched("Show S01E01.mkv", 100);
    watched("Show S01E02.mkv", 100);
    createWindow();
    window->openLocation(path("Show S01E01.mkv"));
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    engine->finishLoading(100);
    window->setFullscreen(true);
    QThreadPool& pool = chobi::background::lookups();
    const int threads = pool.maxThreadCount();
    QSemaphore drive;
    const auto online = qScopeGuard([&] {
      drive.release();
      pool.setMaxThreadCount(threads);
    });
    pool.setMaxThreadCount(1);
    pool.start([&drive] { drive.acquire(); });
    engine->s.position = 100;
    emit engine->positionChanged(100);
    engine->s.eofReached = true;
    emit engine->eofReachedChanged(true);
    engine->setPaused(true);
    QTRY_VERIFY_WITH_TIMEOUT(!window->controlsVisible(), 10000);
    drive.release();
    QTRY_VERIFY(!window->nextEpisodeText().isEmpty());
    QVERIFY(window->controlsVisible());
  }
};

QTEST_MAIN(ContinueWatchingTest)
#include "test_continue_watching.moc"
