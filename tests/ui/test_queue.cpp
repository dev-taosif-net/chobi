// SPDX-License-Identifier: GPL-3.0-or-later
// Several videos in a row: dropped, opened or in a folder, the dialog that arranges them, and what
// happens at the end of a video, with the sleep timer too.
#include <QtTest>

#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>

#include "FakeEngine.h"
#include "FakeMediaControls.h"
#include "WaitForBackground.h"
#include "app/GlassMenu.h"
#include "app/MainWindow.h"
#include "app/MediaProbe.h"
#include "app/QueueDialog.h"
#include "app/ResumeService.h"
#include "app/ShortcutsDialog.h"
#include "core/ResumeStore.h"

using chobi::MainWindow;
using chobi::QueueDialog;
using chobi::core::Repeat;

class QueueTest : public QObject {
  Q_OBJECT

  QTemporaryDir temp_;
  QDir dir_;
  int folders_ = 0;
  FakeEngine* engine = nullptr;
  MainWindow* window = nullptr;
  FakeMediaControls* controls = nullptr;
  std::shared_ptr<chobi::ResumeService> resume;

  QStringList files(const QStringList& names) {
    QStringList paths;
    for (const QString& name : names) {
      const QString path = dir_.filePath(name);
      QDir().mkpath(QFileInfo(path).path());
      QFile f(path);
      if (f.open(QIODevice::WriteOnly)) f.write("x");
      paths << path;
    }
    return paths;
  }

  static QList<QUrl> urls(const QStringList& paths) {
    QList<QUrl> out;
    for (const QString& p : paths) out << QUrl::fromLocalFile(p);
    return out;
  }

  void drop(const QStringList& paths) {
    QMimeData mime;
    mime.setUrls(urls(paths));
    const QPointF at(window->width() / 2.0, window->height() / 2.0);
    QDragEnterEvent enter(at.toPoint(), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window, &enter);
    QDropEvent event(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window, &event);
  }

  QString lastOpened() const {
    return engine->opened.empty() ? QString()
                                  : QString::fromStdString(engine->opened.back().location);
  }

  // Waits until `path` is the one that opened last and "loads" it.
  void load(const QString& path) {
    QTRY_COMPARE(lastOpened(), path);
    engine->s.eofReached = false;
    engine->s.paused = false;
    engine->finishLoading(100);
  }

  void startQueue(const QStringList& paths) {
    window->openLocations(paths);
    load(paths.first());
  }

  QStringList queued() const {
    QStringList out;
    for (const std::string& s : window->queue().items()) out << QString::fromStdString(s);
    return out;
  }

  // Runs `check` while the queue is open, then closes it.
  template <typename Check>
  void withQueue(Check check) {
    bool ran = false;
    QTimer::singleShot(150, this, [&] {
      if (auto* dialog = qobject_cast<QueueDialog*>(QApplication::activeModalWidget())) {
        check(dialog);
        ran = true;
        dialog->reject();
      }
    });
    QTest::keyClick(window, Qt::Key_U);
    QTRY_VERIFY(ran);
    QTRY_VERIFY(!QApplication::activeModalWidget());
  }

  template <typename Check>
  void withSleepMenu(Check check) {
    bool ran = false;
    QTimer::singleShot(100, this, [&] {
      auto* menu = qobject_cast<chobi::GlassMenu*>(QApplication::activePopupWidget());
      if (!menu) return;
      for (QAction* a : menu->actions()) {
        if (!a->text().startsWith("Sleep timer")) continue;
        emit a->menu()->aboutToShow();
        check(a);
        ran = true;
      }
      menu->close();
    });
    QContextMenuEvent event(QContextMenuEvent::Mouse, {60, 40},
                            window->mapToGlobal(QPoint(60, 40)));
    QApplication::sendEvent(window, &event);
    QVERIFY(ran);
  }

  void setSleep(const QString& choice) {
    withSleepMenu([&](QAction* sleep) {
      for (QAction* a : sleep->menu()->actions()) {
        if (a->text() == choice) a->trigger();
      }
    });
  }

 private slots:
  void init() {
    dir_ = QDir(temp_.filePath(QString::number(++folders_)));
    QVERIFY(QDir().mkpath(dir_.path()));
    engine = new FakeEngine;
    controls = new FakeMediaControls;
    resume = std::make_shared<chobi::ResumeService>(dir_.filePath("resume.tsv"));
    MainWindow::Services services{resume, nullptr, {}, {"en"}};
    services.mediaControls = controls;
    services.sleepMinuteMs = 20;
    window = new MainWindow(engine, new QWidget, services);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
  }

  void cleanup() {
    delete window;
    delete controls;
    delete engine;
    waitForBackground();
  }

  void collectsVideos() {
    const QStringList all = files({"b/Ep 10.mkv", "b/Ep 2.mkv", "b/notes.txt", "b/Ep 2.srt",
                                   "b/deep/er/1.MP4", "b/.hidden/x.mkv", "a.mkv", "b/.y.mkv",
                                   "b/._Ep 2.mkv"});
    const auto collect = [](const QStringList& from) {
      QStringList out;
      for (const std::string& s : chobi::collectVideos(from)) out << QString::fromStdString(s);
      return out;
    };
    QCOMPARE(collect({dir_.filePath("b"), all[6]}), QStringList({all[6], all[1], all[0], all[4]}));
    QCOMPARE(collect({all[0], dir_.filePath("b"), all[0]}),
             QStringList({all[1], all[0], all[4]}));  // each once
    QCOMPARE(collect({"https://example.com/z", all[6]}),
             QStringList({all[6], "https://example.com/z"}));
    QVERIFY(collect({all[2], all[3], dir_.filePath("b/.hidden/none")}).isEmpty());
    QVERIFY(collect({}).isEmpty());
#ifndef Q_OS_WIN
    // A link back up must not go round and round.
    QVERIFY(QFile::link(dir_.filePath("b"), dir_.filePath("b/deep/up")));
    QCOMPARE(collect({dir_.filePath("b")}).size(), 3);
#endif
  }

  void severalDroppedFilesPlayInOrder() {
    const QStringList v = files({"Ep 1.mkv", "Ep 2.mkv", "Ep 10.mkv"});
    drop({v[2], v[0], v[1]});
    load(v[0]);
    QCOMPARE(queued(), v);
    QCOMPARE(window->queue().current(), std::optional<std::size_t>(0));

    engine->reachEnd();
    load(v[1]);
    QVERIFY(window->nextEpisodeText().isEmpty());  // at once, without a countdown
    engine->reachEnd();
    load(v[2]);
    const std::size_t opened = engine->opened.size();
    engine->reachEnd();
    QTest::qWait(100);
    QCOMPARE(engine->opened.size(), opened);  // that was the last one
    QVERIFY(engine->s.paused);
    QVERIFY(window->nextEpisodeText().isEmpty());
  }

  void aFolderBecomesTheQueue() {
    const QStringList v = files({"show/s1/1.mkv", "show/s2/1.mkv", "show/s2/2.mkv"});
    drop({dir_.filePath("show")});
    load(v[0]);
    QCOMPARE(queued(), v);
    window->openLocation(dir_.filePath("show/s2"));  // also from a menu or the command line
    load(v[1]);
    QCOMPARE(queued(), QStringList({v[1], v[2]}));
    QCOMPARE(window->currentLocation(), v[1]);
  }

  void oneVideoIsNoQueue() {
    const QStringList v = files({"one/film.mkv", "one/cover.jpg"});
    drop({dir_.filePath("one")});
    load(v[0]);
    QVERIFY(window->queue().empty());
    window->openLocations(v);  // the other is a picture
    QTRY_COMPARE(engine->opened.size(), std::size_t{2});
    QVERIFY(window->queue().empty());
  }

  void aFolderWithoutVideosSaysSo() {
    const QStringList v = files({"empty/readme.txt", "film.mkv", "film2.mkv"});
    startQueue({v[1], v[2]});
    window->openLocation(dir_.filePath("empty"));
    QTRY_VERIFY(window->centerText().contains("There are no videos in this folder."));
    QVERIFY(!engine->s.loaded);
  }

  void openingSomethingElseEndsTheQueue() {
    const QStringList v = files({"a.mkv", "b.mkv", "c.mkv"});
    startQueue({v[0], v[1]});
    window->openLocation(v[2]);
    load(v[2]);
    QVERIFY(window->queue().empty());
    // A list that is still being read when something else opens comes too late.
    window->openLocations({v[0], v[1]});
    window->openLocation(v[2]);
    waitForBackground();
    QTest::qWait(50);
    QVERIFY(window->queue().empty());
    QCOMPARE(window->currentLocation(), v[2]);
    window->openLocation({});  // nothing opens, nothing ends
    startQueue({v[0], v[1]});
    window->openLocation({});
    QCOMPARE(queued().size(), 2);
  }

  void keysFollowTheQueueNotTheFolder() {
    const QStringList v = files({"1.mkv", "2.mkv", "3.mkv", "other/9.mkv"});
    startQueue({v[0], v[2], v[3]});
    QTest::keyClick(window, Qt::Key_N);
    load(v[2]);
    QTest::keyClick(window, Qt::Key_N);
    load(v[3]);
    QTest::keyClick(window, Qt::Key_N);
    QCOMPARE(window->osdText(), QString("No next video in the queue"));
    emit controls->triggered(chobi::core::Action::PreviousFile);
    load(v[2]);
    QTest::keyClick(window, Qt::Key_P);
    QTest::keyClick(window, Qt::Key_P);
    QCOMPARE(window->osdText(), QString("No previous video in the queue"));
    load(v[0]);
  }

  void addressesHaveNeighboursInAQueue() {
    const QStringList v = files({"1.mkv"});
    window->openLocations({v[0], "https://example.com/a.mp4"});
    load(v[0]);
    QTest::keyClick(window, Qt::Key_N);
    load("https://example.com/a.mp4");
    QTRY_VERIFY(controls->now().hasNeighbours);
    emit controls->triggered(chobi::core::Action::PreviousFile);
    load(v[0]);
  }

  void brokenVideosAreSkipped() {
    const QStringList v = files({"1.mkv", "2.mkv", "3.mkv"});
    const QString gone = dir_.filePath("2 gone.mkv");
    startQueue({v[0], v[1], gone, v[2]});
    engine->reachEnd();
    QTRY_COMPARE(lastOpened(), v[1]);
    emit engine->fileFailed("corrupt");  // on to the next one, which isn't there at all
    load(v[2]);
    QVERIFY(window->centerText().isEmpty());
    QVERIFY(window->osdText().contains("Skipped"));

    // Backwards too.
    QTest::keyClick(window, Qt::Key_P);
    QTRY_COMPARE(lastOpened(), v[1]);
    emit engine->fileFailed("corrupt");
    load(v[0]);
  }

  void aQueueOfOnlyBrokenVideosEnds() {
    const QStringList v = files({"1.mkv", "2.mkv", "3.mkv"});
    startQueue(v);
    withQueue([&](QueueDialog* d) { emit d->repeatRequested(Repeat::All); });
    engine->reachEnd();
    for (int i = 0; i < 20 && window->centerText().isEmpty(); ++i) {
      const std::size_t opened = engine->opened.size();
      QTest::qWait(50);
      if (engine->opened.size() == opened) emit engine->fileFailed("corrupt");
    }
    QVERIFY(window->centerText().contains("Cannot play"));
    QVERIFY(engine->opened.size() <= 5);
  }

  void aBrokenVideoTheUserPickedStaysOnShow() {
    const QStringList v = files({"1.mkv", "2.mkv", "3.mkv"});
    startQueue(v);
    withQueue([&](QueueDialog* d) { emit d->playRequested(1); });
    QTRY_COMPARE(lastOpened(), v[1]);
    emit engine->fileFailed("corrupt");
    QVERIFY(window->centerText().contains("corrupt"));
    QCOMPARE(lastOpened(), v[1]);
    QTest::keyClick(window, Qt::Key_N);
    load(v[2]);
  }

  void repeats() {
    const QStringList v = files({"1.mkv", "2.mkv"});
    startQueue(v);
    withQueue([&](QueueDialog* d) {
      emit d->repeatRequested(Repeat::One);
      QCOMPARE(d->findChild<QPushButton*>("repeat")->text(), QString("Repeat: this video"));
    });
    engine->reachEnd();
    QTRY_VERIFY(!engine->s.paused);
    QCOMPARE(engine->seeks.back(), 0.0);
    QCOMPARE(lastOpened(), v[0]);
    QTest::keyClick(window, Qt::Key_N);  // the user may still go on
    load(v[1]);
    withQueue([&](QueueDialog* d) { emit d->repeatRequested(Repeat::All); });
    engine->reachEnd();
    load(v[0]);
    QTest::keyClick(window, Qt::Key_P);
    load(v[1]);
  }

  void oneVideoRepeatsWithoutAQueue() {
    const QStringList v = files({"1.mkv", "2.mkv"});
    window->openLocation(v[0]);
    load(v[0]);
    withQueue([&](QueueDialog* d) { emit d->repeatRequested(Repeat::One); });
    engine->reachEnd();
    QTRY_VERIFY(!engine->s.paused);
    QCOMPARE(engine->opened.size(), std::size_t{1});
  }

  // Paused long before, and taken to the end by hand: the user is looking at that picture.
  void lookingAtTheEndWhilePausedStaysThere() {
    const QStringList v = files({"1.mkv", "2.mkv"});
    startQueue(v);
    engine->setPaused(true);
    QTest::qWait(600);
    engine->s.position = 100;
    engine->s.eofReached = true;
    emit engine->eofReachedChanged(true);
    QTest::qWait(100);
    QCOMPARE(lastOpened(), v[0]);
  }

  // The engine may tell the two in either order.
  void theEndIsTheEndInAnyOrder() {
    const QStringList v = files({"1.mkv", "2.mkv"});
    startQueue(v);
    engine->s.position = 100;
    engine->setPaused(true);
    engine->s.eofReached = true;
    emit engine->eofReachedChanged(true);
    load(v[1]);
    QCOMPARE(engine->opened.size(), std::size_t{2});
  }

  void openingAnotherVideoAtTheVeryEndWins() {
    const QStringList v = files({"1.mkv", "2.mkv", "3.mkv"});
    startQueue({v[0], v[1]});
    engine->reachEnd();
    window->openLocation(v[2]);
    load(v[2]);
    QTest::qWait(50);
    QCOMPARE(window->currentLocation(), v[2]);
    QCOMPARE(engine->opened.size(), std::size_t{2});
  }

  void positionsAreSavedAlongTheQueue() {
    const QStringList v = files({"1.mkv", "2.mkv"});
    startQueue(v);
    engine->seekAbsolute(50, true);
    QTest::keyClick(window, Qt::Key_N);
    load(v[1]);
    waitForBackground();
    QCOMPARE(resume->lookup(chobi::core::ResumeStore::makeKey("1.mkv", 1)).value_or(-1), 50.0);
    QTest::keyClick(window, Qt::Key_P);
    QTRY_COMPARE(lastOpened(), v[0]);
    QCOMPARE(engine->opened.back().start, 50.0);
  }

  void theDialogArrangesTheQueue() {
    const QStringList v = files({"1.mkv", "2.mkv", "3.mkv", "x/4.mkv"});
    startQueue(v);
    withQueue([&](QueueDialog* d) {
      auto* list = d->findChild<QListWidget*>("queue");
      const auto press = [d](const char* name) {
        auto* b = d->findChild<QPushButton*>(name);
        QVERIFY(b->isEnabled());
        b->click();
      };
      QVERIFY(list->isVisible());
      QCOMPARE(list->count(), 4);
      QCOMPARE(list->item(0)->text(), QString("1"));
      QCOMPARE(list->currentRow(), 0);

      QTest::keyClick(list, Qt::Key_Down, Qt::ControlModifier);
      QCOMPARE(queued(), QStringList({v[1], v[0], v[2], v[3]}));
      QCOMPARE(list->currentRow(), 1);
      QCOMPARE(window->queue().current(), std::optional<std::size_t>(1));
      QTest::keyClick(list, Qt::Key_Up, Qt::ControlModifier);
      QTest::keyClick(list, Qt::Key_Up, Qt::ControlModifier);  // it is the first already
      QCOMPARE(queued(), v);

      list->setCurrentRow(3);
      QTest::keyClick(list, Qt::Key_Delete);
      QCOMPARE(queued(), v.mid(0, 3));
      QCOMPARE(list->currentRow(), 2);
      press("remove");
      QCOMPARE(queued(), v.mid(0, 2));

      emit d->addRequested({v[3], v[2]});
      QTRY_COMPARE(queued(), QStringList({v[0], v[1], v[2], v[3]}));
      press("shuffle");
      QCOMPARE(queued().first(), v[0]);
      QCOMPARE(queued().size(), 4);
      press("sort");
      QCOMPARE(queued(), v);

      list->setCurrentRow(2);
      QTest::keyClick(list, Qt::Key_Return);
      QTRY_COMPARE(lastOpened(), v[2]);
      QCOMPARE(window->queue().current(), std::optional<std::size_t>(2));

      press("clear");
      QVERIFY(window->queue().empty());
      QVERIFY(!list->isVisible());
      for (const char* name : {"clear", "remove", "sort", "shuffle"}) {
        QVERIFY(!d->findChild<QPushButton*>(name)->isEnabled());
      }
    });
    QCOMPARE(window->currentLocation(), v[2]);  // the video itself plays on
  }

  void draggingARowMovesIt_data() {
    QTest::addColumn<int>("from");
    QTest::addColumn<int>("over");
    QTest::addColumn<bool>("below");
    QTest::addColumn<QString>("order");
    QTest::newRow("down") << 0 << 1 << true << "2134";
    QTest::newRow("down, above the row") << 0 << 2 << false << "2134";
    QTest::newRow("up") << 3 << 0 << false << "4123";
    QTest::newRow("onto itself") << 1 << 1 << true << "1234";
    QTest::newRow("below the last one") << 1 << -1 << true << "1342";
  }
  void draggingARowMovesIt() {
    QFETCH(int, from);
    QFETCH(int, over);
    QFETCH(bool, below);
    startQueue(files({"1.mkv", "2.mkv", "3.mkv", "4.mkv"}));
    withQueue([&](QueueDialog* d) {
      auto* list = d->findChild<QListWidget*>("queue");
      list->setCurrentRow(from);
      const QRect row = over < 0 ? QRect() : list->visualItemRect(list->item(over));
      d->dropCurrentRow(over < 0 ? QPoint(20, list->viewport()->height() - 5)
                                 : QPoint(20, below ? row.bottom() - 3 : row.top() + 3));
      QCOMPARE(list->count(), 4);
    });
    QString order;
    for (const QString& path : queued()) order += QFileInfo(path).completeBaseName();
    QTEST(order, "order");
  }

  void addingToAVideoWithoutAQueue() {
    const QStringList v = files({"a.mkv", "b.mkv", "c.mkv"});
    window->openLocation(v[0]);
    load(v[0]);
    withQueue([&](QueueDialog* d) {
      QVERIFY(!d->findChild<QListWidget*>("queue")->isVisible());
      emit d->addRequested({v[1], v[2]});
      QTRY_COMPARE(queued(), v);
    });
    QCOMPARE(engine->opened.size(), std::size_t{1});  // plays on
    QCOMPARE(window->queue().current(), std::optional<std::size_t>(0));
    withQueue([&](QueueDialog* d) { emit d->addRequested({dir_.filePath("nothing.txt")}); });
    QTRY_COMPARE(window->osdText(), QString("There are no videos in it"));
    QCOMPARE(queued(), v);
  }

  void addingWhileNothingPlaysStartsIt() {
    const QStringList v = files({"a.mkv", "b.mkv"});
    withQueue([&](QueueDialog* d) {
      emit d->addRequested(v);
      QTRY_COMPARE(lastOpened(), v[0]);
    });
    QCOMPARE(queued(), v);
  }

  void removingWhatPlaysGoesOnAfterIt() {
    const QStringList v = files({"a.mkv", "b.mkv", "c.mkv"});
    startQueue(v);
    withQueue([&](QueueDialog* d) { emit d->removeRequested(0); });
    QCOMPARE(window->currentLocation(), v[0]);
    engine->reachEnd();
    load(v[1]);
  }

  void theFileDialogsOfTheQueue() {
    const QStringList v = files({"a.mkv", "sub/b.mkv"});
    withQueue([&](QueueDialog* d) {
      for (const auto& [name, choice] :
           {std::pair{"addVideos", v[0]}, std::pair{"addFolder", dir_.filePath("sub")}}) {
        QTimer::singleShot(100, d, [choice = choice] {
          auto* files = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
          if (!files) return;
          files->findChild<QLineEdit*>()->setText(choice);
          QMetaObject::invokeMethod(files, "accept");
        });
        d->findChild<QPushButton*>(name)->click();
      }
      QTRY_COMPARE(queued(), v);
    });
  }

  void anotherLaunchBringsSeveral() {
    const QStringList v = files({"a.mkv", "b.mkv"});
    window->openFromAnotherLaunch(v, {});
    load(v[0]);
    QCOMPARE(queued(), v);
    window->openFromAnotherLaunch({}, {});  // only comes to the front
    QCOMPARE(queued(), v);
  }

  void theSleepTimerPauses() {
    const QStringList v = files({"a.mkv", "b.mkv"});
    startQueue(v);
    engine->seekAbsolute(60, true);
    setSleep("15 minutes");
    QCOMPARE(window->osdText(), QString("Pauses in 15 min"));
    withSleepMenu([&](QAction* sleep) {
      QVERIFY(sleep->text().endsWith(" min"));
      QStringList checked;
      for (QAction* a : sleep->menu()->actions()) {
        if (a->isChecked()) checked << a->text();
      }
      QCOMPARE(checked, QStringList("15 minutes"));
    });
    QTRY_VERIFY(engine->s.paused);
    QCOMPARE(window->osdText(), QString("Paused by the sleep timer"));
    waitForBackground();
    QCOMPARE(resume->lookup(chobi::core::ResumeStore::makeKey("a.mkv", 1)).value_or(-1), 60.0);
    engine->setPaused(false);  // once is enough
    QTest::qWait(400);
    QVERIFY(!engine->s.paused);
    withSleepMenu([&](QAction* sleep) { QCOMPARE(sleep->text(), QString("Sleep timer")); });
  }

  void theSleepTimerCanBeTurnedOff() {
    startQueue(files({"a.mkv", "b.mkv"}));
    setSleep("15 minutes");
    setSleep("Off");
    QCOMPARE(window->osdText(), QString("Sleep timer off"));
    QTest::qWait(450);
    QVERIFY(!engine->s.paused);
  }

  void sleepAtTheEndOfTheVideo() {
    const QStringList v = files({"a.mkv", "b.mkv"});
    startQueue(v);
    withQueue([&](QueueDialog* d) { emit d->repeatRequested(Repeat::One); });
    setSleep("At the end of this video");
    QTest::qWait(400);
    QVERIFY(!engine->s.paused);
    engine->reachEnd();
    QTRY_COMPARE(window->osdText(), QString("Paused by the sleep timer"));
    QTest::qWait(100);
    QVERIFY(engine->s.paused);  // neither again nor the next one
    QCOMPARE(lastOpened(), v[0]);
  }

  // The next episode would keep the room bright.
  void nothingFollowsAfterFallingAsleep() {
    const QStringList v = files({"Show S01E01.mkv", "Show S01E02.mkv"});
    window->openLocation(v[0]);
    load(v[0]);
    setSleep("At the end of this video");
    engine->reachEnd();
    QTRY_COMPARE(window->osdText(), QString("Paused by the sleep timer"));
    waitForBackground();
    QTest::qWait(100);
    QVERIFY(window->nextEpisodeText().isEmpty());
  }

  void fallsAsleepWhileAVideoOpens() {
    const QStringList v = files({"a.mkv", "b.mkv"});
    startQueue(v);
    setSleep("15 minutes");
    QTest::keyClick(window, Qt::Key_N);
    QTRY_COMPARE(lastOpened(), v[1]);
    QTRY_COMPARE(window->osdText(), QString("Paused by the sleep timer"));
    engine->s.paused = false;
    engine->finishLoading(100);
    QVERIFY(engine->s.paused);
    QTest::keyClick(window, Qt::Key_P);
    load(v[0]);
    QVERIFY(!engine->s.paused);  // only that one
  }

  void theListOfShortcutsOpensAndCloses() {
    for (const int key : {int(Qt::Key_Question), int(Qt::Key_F1)}) {
      bool ran = false;
      QTimer::singleShot(150, this, [&] {  // the dialog has an event loop of its own
        QWidget* dialog = QApplication::activeModalWidget();
        if (!dialog) return;
        ran = qobject_cast<chobi::ShortcutsDialog*>(dialog) && dialog->isVisible() &&
              dialog->height() <= window->screen()->availableGeometry().height();
        QTest::keyClick(dialog, static_cast<Qt::Key>(key));
        if (dialog->isVisible()) {
          ran = false;
          dialog->close();
        }
      });
      QTest::keyClick(window, static_cast<Qt::Key>(key));
      QTRY_VERIFY(ran);
      QTRY_VERIFY(!QApplication::activeModalWidget());
    }
  }
};

QTEST_MAIN(QueueTest)
#include "test_queue.moc"
