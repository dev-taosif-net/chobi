// SPDX-License-Identifier: GPL-3.0-or-later
// The start screen without a video: the pictures, the button that opens one, how they share the
// window with the unfinished videos, and what a file held over the window changes.
#include <QtTest>

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QScopeGuard>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThreadPool>

#include <memory>

#include "FakeEngine.h"
#include "WaitForBackground.h"
#include "app/ContinueList.h"
#include "app/ControlsBar.h"
#include "app/MainWindow.h"
#include "app/ResumeService.h"
#include "app/Settings.h"
#include "app/StageView.h"
#include "app/StartScreen.h"
#include "app/Theme.h"
#include "app/UiText.h"

using chobi::ContinueList;
using chobi::MainWindow;
using chobi::OpenButton;
using chobi::StageView;
using chobi::StartLayout;

namespace {

// Counts events of one type.
class Counter final : public QObject {
 public:
  Counter(QWidget* target, QEvent::Type type) : type_(type) { target->installEventFilter(this); }
  int count = 0;

  bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() == type_) ++count;
    return false;
  }

 private:
  QEvent::Type type_;
};

}  // namespace

class StartScreenTest : public QObject {
  Q_OBJECT

  std::unique_ptr<QTemporaryDir> dir;
  FakeEngine* engine = nullptr;
  MainWindow* window = nullptr;
  std::shared_ptr<chobi::ResumeService> resume;

  QString path(const QString& name) const { return dir->filePath(name); }

  void touch(const QString& name) {
    QFile file(path(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
  }

  void watched(int count) {
    for (int i = 0; i < count; ++i) {
      const QString name = QStringLiteral("Video %1.mkv").arg(i);
      touch(name);
      resume->record(chobi::core::ResumeStore::makeKey(name.toStdString(), 1), path(name), 600,
                     3600);
    }
  }

  void createWindow() {
    window = new MainWindow(engine, new QWidget, {resume, nullptr, {}, {"en"}});
    window->show();
  }

  OpenButton* button() const { return window->findChild<OpenButton*>(); }
  ContinueList* list() const { return window->findChild<ContinueList*>(); }
  StageView* stage() const { return window->findChild<StageView*>(); }
  QPoint onButton() const { return button()->geometry().center(); }

  void hold(const QString& url) {
    QMimeData mime;
    mime.setUrls({QUrl(url)});
    QDragEnterEvent enter(QPoint(200, 100), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window, &enter);
  }

  void moveAway() {
    QDragLeaveEvent leave;
    QApplication::sendEvent(window, &leave);
  }

  // Answers the file dialogs `click` leads to; returns how many there were. The first may open, and
  // wait, before `click` returns.
  template <typename Click>
  int dialogsAfter(Click click, const QString& file) {
    int dialogs = 0;
    QTimer timer;
    connect(&timer, &QTimer::timeout, this, [&] {
      auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
      if (!dialog) return;
      ++dialogs;
      if (file.isEmpty()) {
        dialog->reject();
      } else {
        dialog->findChild<QLineEdit*>()->setText(file);  // as typed
        QMetaObject::invokeMethod(dialog, "accept");
      }
    });
    timer.start(50);
    click();
    QTest::qWait(400);
    return dialogs;
  }

 private slots:
  void initTestCase() {
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    chobi::theme::apply(*qApp);
  }

  void init() {
    dir = std::make_unique<QTemporaryDir>();
    engine = new FakeEngine;
    resume = std::make_shared<chobi::ResumeService>(path("resume.tsv"),
                                                    [] { return std::int64_t{1'800'000'000}; });
  }

  void cleanup() {
    delete window;
    window = nullptr;
    delete engine;
    waitForBackground();
    chobi::applyUiLanguage("en");
  }

  void theButtonOpensAVideo() {
    touch("Film.mkv");
    createWindow();
    QTRY_VERIFY(button()->isVisible());
    QCOMPARE(button()->accessibleName(), QStringLiteral("Open video"));
    QCOMPARE(button()->focusPolicy(), Qt::NoFocus);
    const auto click = [&] {
      QTest::mouseClick(window->windowHandle(), Qt::LeftButton, {}, onButton());
    };
    QCOMPARE(dialogsAfter(click, path("Film.mkv")), 1);
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    QCOMPARE(QString::fromStdString(engine->opened.back().location), path("Film.mkv"));
    QVERIFY(!button()->isVisible());
    engine->finishLoading(3600);
    window->resize(1100, 700);
    QVERIFY(!button()->isVisible());
  }

  void aDoubleClickOpensOneDialog() {
    createWindow();
    QTRY_VERIFY(button()->isVisible());
    const auto click = [&] {
      QTest::mouseDClick(window->windowHandle(), Qt::LeftButton, {}, onButton());
    };
    QCOMPARE(dialogsAfter(click, {}), 1);
    QVERIFY(!window->isFullscreen());
    QVERIFY(engine->opened.empty());
    QVERIFY(button()->isVisible());  // cancelled: as before
  }

  void restOfTheWindowWorksAsBefore() {
    createWindow();
    QTRY_VERIFY(button()->isVisible());
    engine->s.volume = 50;
    QTest::wheelEvent(window->windowHandle(), onButton(), QPoint(0, 120));
    QTRY_COMPARE(engine->s.volume, 55.0);
    QVERIFY(!button()->acceptDrops());  // Qt gives drops to the window
    QTest::mouseDClick(window->windowHandle(), Qt::LeftButton, {}, {120, 120});
    QTRY_VERIFY(window->isFullscreen());
    QVERIFY(button()->isVisible());
  }

  void hiddenAfterAnError() {
    createWindow();
    QTRY_VERIFY(button()->isVisible());
    window->openLocation(path("missing.mkv"));
    QVERIFY(!button()->isVisible());  // at once
    QTRY_VERIFY(!window->centerText().isEmpty());
    QVERIFY(!button()->isVisible());
  }

  void nothingFlashesUpWhenAVideoIsGiven() {
    touch("Film.mkv");
    watched(2);
    createWindow();
    Counter shown(button(), QEvent::Show);
    window->openLocation(path("Film.mkv"));
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    engine->finishLoading(3600);
    QTest::qWait(600);  // longer than the start screen waits for a drive
    QCOMPARE(shown.count, 0);
  }

  // Else the pictures would first be in the middle and then jump aside.
  void appearsTogetherWithTheList() {
    watched(3);
    waitForBackground();
    QElapsedTimer t;
    t.start();
    createWindow();
    QVERIFY(!button()->isVisible());
    struct Watcher : QObject {
      ContinueList* list;
      bool early = false;
      bool eventFilter(QObject*, QEvent* e) override {
        if (e->type() == QEvent::Show && !list->isVisible()) early = true;
        return false;
      }
    } watcher;
    watcher.list = list();
    button()->installEventFilter(&watcher);
    QTRY_VERIFY(button()->isVisible());
    QVERIFY(list()->isVisible());
    if (t.elapsed() < 500) QVERIFY(!watcher.early);  // else it rightly gave up waiting
  }

  void aStuckDriveHoldsNothingUp() {
    watched(1);
    waitForBackground();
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
    createWindow();
    QTRY_VERIFY_WITH_TIMEOUT(button()->isVisible(), 3000);
    QVERIFY(!list()->isVisible());
    drive.release();
    QTRY_VERIFY(list()->isVisible());
    QVERIFY(button()->isVisible() && !button()->geometry().intersects(list()->geometry()));
  }

  void aHeldVideoSaysDropToPlay() {
    touch("Film.mkv");
    createWindow();
    QTRY_VERIFY(button()->isVisible());
    const QImage before = stage()->grab().toImage();
    hold(QStringLiteral("file:///tmp/Film.srt"));
    QVERIFY(button()->isVisible());
    QVERIFY(stage()->grab().toImage() == before);
    moveAway();
    for (const char* url : {"mailto:someone", "file:///tmp/Films", "file:///tmp/Film.pdf"}) {
      hold(QString::fromLatin1(url));
      QVERIFY2(button()->isVisible(), url);
      moveAway();
    }
    for (const char* url : {"file:///tmp/Film.mkv", "https://example.com/film"}) {
      hold(QString::fromLatin1(url));
      QVERIFY(!button()->isVisible());
      QVERIFY(stage()->grab().toImage() != before);
      moveAway();
      QVERIFY(button()->isVisible());
      QVERIFY(stage()->grab().toImage() == before);
    }

    hold(QUrl::fromLocalFile(path("Film.mkv")).toString());
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(path("Film.mkv"))});
    QDropEvent drop(QPointF(200, 100), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window, &drop);
    QTRY_COMPARE(engine->opened.size(), std::size_t{1});
    QVERIFY(!button()->isVisible());
  }

  void aHeldVideoWithUnfinishedOnes() {
    watched(5);
    createWindow();
    QTRY_VERIFY(list()->isVisible() && button()->isVisible());
    for (const auto& [size, listStays] : {std::pair{QSize(960, 540), true},
                                          {QSize(640, 400), false},
                                          {QSize(360, 220), false}}) {
      window->resize(size);
      const QRect listBefore = list()->geometry(), buttonBefore = button()->geometry();
      hold(QStringLiteral("file:///tmp/Film.MKV"));
      QVERIFY(!button()->isVisible());
      QCOMPARE(list()->isVisible(), listStays);
      moveAway();
      QVERIFY(button()->isVisible() && list()->isVisible());
      QCOMPARE(list()->geometry(), listBefore);
      QCOMPARE(button()->geometry(), buttonBefore);
    }
  }

  // The layout by itself, in both languages, in every space a window may leave.
  void nothingOverlaps_data() {
    QTest::addColumn<QString>("language");
    QTest::newRow("English") << QStringLiteral("en");
    QTest::newRow("Bangla") << QStringLiteral("bn");
  }

  void nothingOverlaps() {
    QFETCH(QString, language);
    chobi::applyUiLanguage(language);
    ContinueList videos;
    OpenButton open;
    QStringList problems;
    for (int count : {0, 1, 3, 5}) {
      videos.setVideos(std::vector<ContinueList::Entry>(static_cast<std::size_t>(count),
                                                        {"key", "/tmp/a.mkv", 50, 0, 100, {}}));
      for (int w = 336; w <= 1900; w += 17) {
        for (int h = 80; h <= 1000; h += 23) {
          const QRect space(12, 12, w, h);
          const StartLayout s =
              layoutStart(space, videos.preferredSize({chobi::startListWidth(w), h}), open);
          const auto fail = [&](const char* what) {
            problems << QStringLiteral("%1 videos, %2x%3: %4")
                            .arg(count)
                            .arg(w)
                            .arg(h)
                            .arg(QLatin1String(what));
          };
          if (s.button.isEmpty()) fail("no button");
          for (const QRect& part : {s.list, s.picture, s.button, s.hint}) {
            if (!part.isEmpty() && !space.contains(part)) fail("cut off");
          }
          if (s.picture.intersects(s.list) || s.picture.intersects(s.button) ||
              s.picture.intersects(s.hint) || s.hint.intersects(s.button) ||
              s.hint.intersects(s.list)) {
            fail("overlap");
          }
          if (s.compactButton != s.button.intersects(s.list)) fail("button and list");
          if (s.compactButton && !s.list.contains(s.button)) fail("button half on the list");
          if (s.button.size() != open.sizeFor(s.compactButton)) fail("words cut off");
        }
      }
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.mid(0, 10).join('\n')));
  }

  void fitsTheWindow() {
    watched(5);
    createWindow();
    QTRY_VERIFY(button()->isVisible());
    const auto* controls = window->findChild<chobi::ControlsBar*>();
    for (const QSize& size : {QSize(360, 220), QSize(480, 300), QSize(640, 400), QSize(960, 540),
                              QSize(1195, 645), QSize(1900, 1000), QSize(360, 700)}) {
      window->resize(size);
      const QString where = QStringLiteral("%1x%2").arg(size.width()).arg(size.height());
      QVERIFY2(button()->isVisible(), qPrintable(where));
      QVERIFY2(window->rect().contains(button()->geometry()), qPrintable(where));
      QVERIFY2(button()->geometry().bottom() < controls->y(), qPrintable(where));
      QVERIFY2(window->childAt(onButton()) == button(), qPrintable(where));  // nothing on top
      for (auto* row : list()->findChildren<QAbstractButton*>("continueRow")) {
        if (!row->isVisible()) continue;
        const QRect place(row->mapTo(window, QPoint(0, 0)), row->size());
        QVERIFY2(!place.intersects(button()->geometry()), qPrintable(where));
      }
    }
  }

  void changesLanguageAtOnce() {
    createWindow();
    QTRY_VERIFY(button()->isVisible());
    chobi::applyUiLanguage("bn");
    QTRY_COMPARE(button()->text(), QStringLiteral("ভিডিও খুলুন"));
    QTRY_COMPARE(button()->size(), button()->sizeFor(false));
    QVERIFY(qAbs(onButton().x() - window->rect().center().x()) <= 1);
  }

  void idleCostsNothing() {
    createWindow();
    QTRY_VERIFY(button()->isVisible());
    QTest::qWait(200);
    Counter painted(stage(), QEvent::Paint);
    QTest::qWait(400);
    QCOMPARE(painted.count, 0);
  }

  void picturesAtAnyScale() {
    for (const int width : {116, 544, 1088}) {
      for (const bool waiting : {false, true}) {
        QImage image(width, width * 250 / 400, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        QElapsedTimer t;
        t.start();
        chobi::paintPictures(&p, image.rect(), waiting);
        p.end();
        qInfo() << width << waiting << t.elapsed() << "ms";
        QCOMPARE(qAlpha(image.pixel(image.rect().center())), 255);
        QCOMPARE(qAlpha(image.pixel(0, 0)), 0);  // nothing reaches the corners
        QCOMPARE(qAlpha(image.pixel(width - 1, image.height() - 1)), 0);
      }
    }
  }
};

QTEST_MAIN(StartScreenTest)
#include "test_start_screen.moc"
