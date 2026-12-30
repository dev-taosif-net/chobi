// SPDX-License-Identifier: GPL-3.0-or-later
// The window's look and layout with the real theme: fonts and icons load, the bars keep every
// control visible at any width, menus and settings work, and the video surface is told which
// parts of the picture lie under glass.
#include <QtTest>

#include <QCheckBox>
#include <QFontDatabase>
#include <QGlyphRun>
#include <QLabel>
#include <QPushButton>
#include <QRawFont>
#include <QScrollBar>
#include <QTextLayout>
#include <QToolButton>

#include <algorithm>
#include <functional>

#include "FakeEngine.h"
#include "app/ControlsBar.h"
#include "app/GlassMenu.h"
#include "app/MainWindow.h"
#include "app/NextEpisodeBar.h"
#include "app/SeekHint.h"
#include "app/SeekSlider.h"
#include "app/SettingsDialog.h"
#include "app/Theme.h"
#include "app/TitleBar.h"
#include "app/UiText.h"
#include "app/UpdateBar.h"
#include "core/Text.h"
#include "engine/IVideoSurface.h"

#ifdef Q_OS_WIN
#include <windows.h>

#include <shellapi.h>
#endif

using chobi::AppSettings;
using chobi::ControlsBar;
using chobi::GlassMenu;
using chobi::MainWindow;
using chobi::NextEpisodeBar;
using chobi::UpdateBar;

namespace {

class RecordingSurface final : public QWidget, public chobi::IVideoSurface {
 public:
  std::vector<chobi::GlassRegion> regions;

  QWidget* widget() override { return this; }
  QString backendName() const override { return QStringLiteral("test"); }
  void setGlassRegions(std::vector<chobi::GlassRegion> r) override { regions = std::move(r); }
};

// Every visible child lies inside its parent and none covers another.
QString layoutProblem(const QWidget* bar) {
  QList<QWidget*> children;
  for (QWidget* w : bar->findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) {
    if (!w->isHidden()) children << w;
  }
  for (int i = 0; i < children.size(); ++i) {
    const QRect r = children[i]->geometry();
    const QString name = QStringLiteral("%1 %2").arg(
        QLatin1String(children[i]->metaObject()->className()), children[i]->toolTip());
    if (r.isEmpty() || !bar->rect().contains(r)) return name + QStringLiteral(" is cut off");
    for (int j = i + 1; j < children.size(); ++j) {
      if (r.intersects(children[j]->geometry())) {
        return name + QStringLiteral(" overlaps ") + children[j]->toolTip();
      }
    }
  }
  return {};
}

chobi::core::Track track(std::int64_t id, chobi::core::TrackType type, const char* language,
                         bool selected) {
  chobi::core::Track t;
  t.id = id;
  t.type = type;
  t.language = language;
  t.codec = "aac";
  t.selected = selected;
  return t;
}

}  // namespace

class LookTest : public QObject {
  Q_OBJECT

  FakeEngine* engine = nullptr;
  RecordingSurface* surface = nullptr;
  MainWindow* window = nullptr;

  void play() {
    engine->t = {track(1, chobi::core::TrackType::Audio, "ben", true),
                 track(2, chobi::core::TrackType::Audio, "eng", false),
                 track(1, chobi::core::TrackType::Subtitle, "ben", true)};
    engine->s.paused = true;
    engine->finishLoading(5532);
  }

  QToolButton* button(const QString& tip) {
    for (QToolButton* b : window->findChildren<QToolButton*>()) {
      if (b->toolTip() == tip) return b;
    }
    return nullptr;
  }

  // Opens the subtitle menu from the control bar; the rows are delay, then size.
  QList<chobi::MenuStepper*> openSubtitleMenu() {
    QTest::mousePress(button(QStringLiteral("Subtitles (S)")), Qt::LeftButton);
    QWidget* menu = QApplication::activePopupWidget();
    return menu ? menu->findChildren<chobi::MenuStepper*>() : QList<chobi::MenuStepper*>();
  }

  // Runs `check` while the context menu is open, then closes it.
  template <typename Check>
  void withContextMenu(Check check) {
    bool ran = false;
    QTimer::singleShot(100, this, [&] {
      auto* menu = qobject_cast<GlassMenu*>(QApplication::activePopupWidget());
      if (menu) {
        check(menu);
        ran = true;
        menu->close();
      }
    });
    const QPoint at(60, 40);
    QContextMenuEvent event(QContextMenuEvent::Mouse, at, window->mapToGlobal(at));
    QApplication::sendEvent(window, &event);
    QVERIFY(ran);
  }

 private slots:
  void initTestCase() { chobi::theme::apply(*qApp); }

  void init() {
    engine = new FakeEngine;
    surface = new RecordingSurface;
    window = new MainWindow(engine, surface, {});
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
  }

  void cleanup() {
    chobi::applyUiLanguage("en");
    delete window;
    window = nullptr;
    delete engine;
  }

  void themeLoads() {
    QCOMPARE(QFontInfo(QApplication::font()).family(), QStringLiteral("Geist"));
    QVERIFY(QApplication::palette().color(QPalette::Window).lightness() < 40);
    const QIcon logo = QApplication::windowIcon();
    for (int side : {16, 32, 256}) {
      const QImage image = logo.pixmap(QSize(side, side), 1.0).toImage();
      QCOMPARE(image.size(), QSize(side, side));
      const QColor play = image.pixelColor(side * 62 / 128, side / 2);  // the amber triangle
      QVERIFY2(play.red() > 200 && play.blue() < 90, qPrintable(play.name()));
    }
  }

  void programCarriesTheLogo() {
#ifdef Q_OS_WIN
    const std::wstring program = QStringLiteral(CHOBI_PROGRAM).replace('/', '\\').toStdWString();
    QVERIFY(ExtractIconExW(program.c_str(), -1, nullptr, nullptr, 0) >= 1);
    // Index 0 is what shortcuts, the taskbar and the installer's file types show.
    HICON large = nullptr;
    QCOMPARE(ExtractIconExW(program.c_str(), 0, &large, nullptr, 1), 1u);
    const QImage image = QImage::fromHICON(large);
    DestroyIcon(large);
    const QColor play = image.pixelColor(image.width() * 62 / 128, image.height() / 2);
    QVERIFY2(play.red() > 200 && play.blue() < 90, qPrintable(play.name()));
#else
    QSKIP("Windows only");
#endif
  }

  void controlBarFitsEveryWidth() {
    ControlsBar bar;
    bar.show();
    for (double duration : {0.0, 100.0, 5532.0, 36000.0}) {
      bar.setDuration(duration);
      bar.setPosition(duration / 3);
      bar.setSpeed(1.25);
      for (int width = 336; width <= 1900; width += 13) {
        bar.resize(width, bar.preferredHeight(width));
        const QString problem = layoutProblem(&bar);
        QVERIFY2(problem.isEmpty(),
                 qPrintable(QStringLiteral("%1 px, %2 s: %3").arg(width).arg(duration).arg(problem)));
      }
    }
  }

  void controlBarOfTheMiniPlayer() {
    ControlsBar bar;
    bar.show();
    const auto shown = [&bar] {
      int n = 0;
      for (QWidget* w : bar.findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) n += !w->isHidden();
      return n;
    };
    const int all = shown();
    bar.setMini(true);
    for (double duration : {0.0, 5532.0, 36000.0}) {
      bar.setDuration(duration);
      for (int width = 224; width <= 1200; width += 13) {
        bar.resize(width, bar.preferredHeight(width));
        QCOMPARE(layoutProblem(&bar), QString());
        QVERIFY2(bar.seekSlider()->width() >= 90, qPrintable(QString::number(width)));
      }
    }
    bar.setMini(false);
    bar.resize(900, bar.preferredHeight(900));
    QCOMPARE(layoutProblem(&bar), QString());
    QCOMPARE(shown(), all);
  }

  void updateBarFitsEveryWidth() {
    UpdateBar bar;
    const std::vector<std::function<void()>> states = {
        [&] { bar.showAvailable("0.5.0", true); }, [&] { bar.showProgress(42, 100); },
        [&] { bar.showInstalled("0.5.0"); },
        [&] { bar.showError("The server sent a file that does not match its signature"); },
        [&] { bar.offerAppEntry(); }};
    for (const auto& state : states) {
      state();
      for (int width = 336; width <= 1400; width += 19) {
        bar.resize(width, bar.preferredHeight(width));
        const QString problem = layoutProblem(&bar);
        QVERIFY2(problem.isEmpty(),
                 qPrintable(QStringLiteral("%1 px, “%2”: %3").arg(width).arg(bar.text(), problem)));
      }
    }
  }

  void nextEpisodeBarFitsEveryWidth() {
    NextEpisodeBar bar;
    for (const char* name : {"E2", "Show S01E02",
                             "A.Rather.Long.Show.Name.S01E02.The.One.With.The.Long.Title.1080p.WEB"}) {
      bar.start(name);
      for (int width = 224; width <= 1400; width += 19) {
        const QSize size = bar.preferredSize(width);
        QVERIFY(size.width() <= width);
        bar.resize(size);
        const QString problem = layoutProblem(&bar);
        QVERIFY2(problem.isEmpty(), qPrintable(QStringLiteral("%1 px: %2").arg(width).arg(problem)));
      }
    }
  }

  void nextEpisodeBarStaysClearOfTheControls() {
    play();
    auto* bar = window->findChild<NextEpisodeBar*>();
    const auto* controls = window->findChild<ControlsBar*>();
    bar->start("A.Rather.Long.Show.Name.S01E02.The.One.With.The.Long.Title.1080p.WEB");
    const auto check = [&] {
      QVERIFY(window->rect().contains(bar->geometry()));
      QVERIFY(!bar->geometry().intersects(controls->geometry()));
      QCOMPARE(bar->geometry().right(), controls->geometry().right());
    };
    for (const QSize& size : {window->minimumSize(), QSize(700, 400), QSize(1400, 800)}) {
      window->resize(size);
      check();
    }
    QTest::keyClick(window, Qt::Key_F);
    QTRY_VERIFY(window->isFullscreen());
    check();
    QVERIFY(!bar->geometry().intersects(window->findChild<chobi::TitleBar*>()->geometry()));
  }

  void smallestWindowStillShowsTheControls() {
    play();
    window->resize(window->minimumSize());
    auto* bar = window->findChild<ControlsBar*>();
    QVERIFY(window->rect().contains(bar->geometry()));
    QCOMPARE(layoutProblem(bar), QString());
  }

  void contextMenuShowsWhatIsPlaying() {
    play();
    withContextMenu([&](GlassMenu* menu) {
      QStringList texts;
      for (QAction* a : menu->actions()) {
        if (!a->text().isEmpty()) texts << a->text();
      }
      QCOMPARE(texts,
               QStringList({"Audio\tBangla", "Subtitles\tBangla",
                            QStringLiteral("Speed\t1") + QChar(0x00D7), "Picture", "Sleep timer",
                            QString::fromUtf8("Queue…\tU"), "Repeat from here\tL", "Screenshot\tC",
                            "Save clip\tV", "Always on top\tT", "Mini player\tI",
                            "Keyboard shortcuts\t?", QStringLiteral("Settings…"), "Quit\tCtrl+Q"}));
    });
    engine->s.subtitlesVisible = false;
    withContextMenu([&](GlassMenu* menu) {
      QCOMPARE(menu->actions().at(2)->text(), QStringLiteral("Subtitles\tOff"));
    });
  }

  // With a gap between them, GNOME on Wayland closes the submenu as soon as it opens.
  void submenusTouchTheirMenu() {
    play();
    engine->t.push_back(track(1, chobi::core::TrackType::Video, "", true));
    withContextMenu([&](GlassMenu* menu) {
      int submenus = 0;
      for (QAction* a : menu->actions()) {
        if (!a->menu()) continue;
        ++submenus;
        menu->setActiveAction(a);
        QTest::keyClick(menu, Qt::Key_Right);
        QTRY_VERIFY(a->menu()->isVisible());
        const QRect sub = a->menu()->geometry(), main = menu->geometry();
        QVERIFY2(sub.intersects(main.adjusted(-1, 0, 1, 0)), qPrintable(a->text()));
        QVERIFY2(sub.intersected(main).width() <= GlassMenu::kPadding, qPrintable(a->text()));
        a->menu()->close();
      }
      QCOMPARE(submenus, 5);
    });
  }

  void contextMenuOfTheMiniPlayerOffersOneWayOut() {
    play();
    window->setMiniPlayer(true);
    QVERIFY(window->isMiniPlayer());
    withContextMenu([&](GlassMenu* menu) {
      QVERIFY(menu->findChild<chobi::MenuTiles*>());
      for (QAction* a : menu->actions()) QVERIFY(!a->text().startsWith("Mini player"));
    });
  }

  void chaptersMenuFollowsTheVideo() {
    play();
    engine->c = {{0, "Intro"}, {60, ""}, {120, "Q&A\tpart\n<b>two</b>"}};
    for (int i = 3; i < 120; ++i) engine->c.push_back({i * 45.0, std::string(200, 'x')});
    emit engine->chaptersChanged();
    engine->s.position = 121;
    withContextMenu([&](GlassMenu* menu) {
      QAction* entry = menu->actions().at(4);
      QCOMPARE(entry->text(), QStringLiteral("Chapters\t3 of 120"));
      GlassMenu* chapters = qobject_cast<GlassMenu*>(entry->menu());
      QVERIFY(chapters);
      menu->setActiveAction(entry);
      QTest::keyClick(menu, Qt::Key_Right);
      QTRY_VERIFY(chapters->isVisible());
      const QList<QAction*> rows = chapters->actions();
      QCOMPARE(rows.size(), 120);
      QCOMPARE(rows.at(0)->text(), QStringLiteral("1. Intro\t0:00:00"));
      QCOMPARE(rows.at(1)->text(), QStringLiteral("Chapter 2\t0:01:00"));
      QCOMPARE(rows.at(2)->text(), QStringLiteral("3. Q&&A part <b>two</b>\t0:02:00"));
      for (int i = 0; i < 120; ++i) QCOMPARE(rows.at(i)->isChecked(), i == 2);
      // One column that scrolls, no wider or taller than the screen.
      QCOMPARE(chapters->actionGeometry(rows.at(0)).x(), chapters->actionGeometry(rows.at(119)).x());
      QVERIFY(chapters->screen()->geometry().contains(chapters->geometry()));
      QVERIFY(chapters->width() < 560);
      QTRY_COMPARE(chapters->activeAction(), rows.at(2));
      rows.at(119)->trigger();
      QCOMPARE(engine->seeks.back(), 119 * 45.0);

      engine->c.clear();  // the next file, without chapters
      emit engine->chaptersChanged();
      QVERIFY(!chapters->isVisible());
      QVERIFY(!entry->isVisible());
    });
    withContextMenu([&](GlassMenu* menu) {
      for (QAction* a : menu->actions()) QVERIFY(!a->text().startsWith("Chapters"));
    });
  }

  void contextMenuRepeatsASection() {
    play();
    const auto choose = [&](const QString& text) {
      withContextMenu([&](GlassMenu* menu) {
        for (QAction* a : menu->actions()) {
          if (a->text() == text) return a->trigger();
        }
        QFAIL(qPrintable(text));
      });
    };
    engine->s.position = 10;
    choose("Repeat from here\tL");
    engine->s.position = 20;
    choose("Repeat up to here\tL");
    QCOMPARE(engine->s.loopStart, 10.0);
    QCOMPARE(engine->s.loopEnd, 20.0);
    choose("Stop repeating\tL");
    QVERIFY(engine->s.loopStart < 0);
  }

  void pictureMenuIsForVideos() {
    play();
    const auto pictureAction = [](GlassMenu* menu) {
      for (QAction* a : menu->actions()) {
        if (a->text().startsWith("Picture")) return a;
      }
      return static_cast<QAction*>(nullptr);
    };
    withContextMenu([&](GlassMenu* menu) { QVERIFY(!pictureAction(menu)->isEnabled()); });
    engine->t.push_back(track(1, chobi::core::TrackType::Video, "", true));
    engine->setAspectRatio(16.0 / 9);
    withContextMenu([&](GlassMenu* menu) {
      QAction* picture = pictureAction(menu);
      QVERIFY(picture->isEnabled());
      QCOMPARE(picture->text(), QStringLiteral("Picture\t16:9"));
      QMenu* sub = picture->menu();
      emit sub->aboutToShow();
      const auto before = sub->findChildren<QObject*>().size();
      emit sub->aboutToShow();
      QCOMPARE(sub->findChildren<QObject*>().size(), before);
      QStringList checked;
      for (QAction* a : sub->actions()) {
        if (a->isChecked()) checked << a->text();
      }
      QCOMPARE(checked, QStringList("16:9"));
      auto* zoom = sub->findChild<chobi::MenuStepper*>();
      emit zoom->stepped(1);
      emit zoom->stepped(1);
      QCOMPARE(zoom->value(), QStringLiteral("120%"));
      sub->actions().at(0)->trigger();
    });
    QCOMPARE(engine->s.zoom, 1.2);
    QVERIFY(engine->s.fillScreen);
  }

  // The three steppers of the picture menu besides zoom, and the switch.
  void pictureMenuTurnsAndBrightens() {
    play();
    engine->t.push_back(track(1, chobi::core::TrackType::Video, "", true));
    withContextMenu([&](GlassMenu* menu) {
      QMenu* sub = nullptr;
      for (QAction* a : menu->actions()) {
        if (a->text().startsWith("Picture")) sub = a->menu();
      }
      QVERIFY(sub);
      emit sub->aboutToShow();
      const auto rows = sub->findChildren<chobi::MenuStepper*>();
      QCOMPARE(rows.size(), 4);
      emit rows[1]->stepped(-1);
      QCOMPARE(rows[1]->value(), QString::fromUtf8("270°"));
      emit rows[1]->stepped(1);
      emit rows[1]->stepped(1);
      emit rows[2]->stepped(1);
      emit rows[3]->stepped(-1);
      QCOMPARE(rows[1]->value(), QString::fromUtf8("90°"));
      QCOMPARE(rows[2]->value(), QStringLiteral("+5"));
      QCOMPARE(rows[3]->value(), QStringLiteral("-5"));
      emit rows[3]->resetRequested();
      QCOMPARE(rows[3]->value(), QStringLiteral("0"));
      sub->resize(sub->sizeHint());
      for (chobi::MenuStepper* row : rows) QCOMPARE(layoutProblem(row), QString());
      QCOMPARE(sub->actions().last()->text(), QStringLiteral("Deinterlace"));
      sub->actions().last()->trigger();
    });
    QCOMPARE(engine->s.rotation, 90);
    QCOMPARE(engine->s.brightness, 5);
    QCOMPARE(engine->s.contrast, 0);
    QVERIFY(engine->s.deinterlace);
    withContextMenu([&](GlassMenu* menu) {
      QStringList texts;
      for (QAction* a : menu->actions()) texts << a->text();
      QVERIFY(texts.contains(QString::fromUtf8("Picture\t90°")));
      QVERIFY(texts.contains("Sleep timer"));
      QVERIFY(texts.contains(QString::fromUtf8("Queue…\tU")));
      QVERIFY(texts.contains("Keyboard shortcuts\t?"));
    });
  }

  void subtitleStyleMenu() {
    play();
    openSubtitleMenu();
    QMenu* style = nullptr;
    for (QAction* a : QApplication::activePopupWidget()->actions()) {
      if (a->text() == QStringLiteral("Style")) style = a->menu();
    }
    QVERIFY(style);
    emit style->aboutToShow();
    const auto objects = style->findChildren<QObject*>().size();
    emit style->aboutToShow();
    QCOMPARE(style->findChildren<QObject*>().size(), objects);  // nothing piles up
    const auto choose = [&](const QString& text) {
      for (QAction* a : style->actions()) {
        if (a->text() == text) a->trigger();
      }
    };
    choose("Yellow");
    choose("Black box");
    QCOMPARE(engine->s.subtitleLook.color, std::size_t{1});
    QCOMPARE(engine->s.subtitleLook.background, std::size_t{2});
    auto* height = style->findChild<chobi::MenuStepper*>();
    QCOMPARE(height->value(), QStringLiteral("Normal"));
    emit height->stepped(1);
    QCOMPARE(height->value(), QStringLiteral("+5%"));
    emit height->resetRequested();
    QCOMPARE(engine->s.subtitleLook.lift, 0);
    style->resize(style->sizeHint());
    QCOMPARE(layoutProblem(height), QString());
    emit style->aboutToShow();
    QStringList checked;
    for (QAction* a : style->actions()) {
      if (a->isChecked()) checked << a->text();
    }
    QCOMPARE(checked, QStringList({"Yellow", "Black box"}));
    QApplication::activePopupWidget()->close();
  }

  void audioDeviceMenu() {
    play();
    const int requests = engine->deviceRequests;
    QTest::mousePress(button(QStringLiteral("Audio track (A)")), Qt::LeftButton);
    QVERIFY(engine->deviceRequests > requests);  // every time: they come and go
    QMenu* devices = nullptr;
    for (QAction* a : QApplication::activePopupWidget()->actions()) {
      if (a->text() == QStringLiteral("Audio device")) devices = a->menu();
    }
    QVERIFY(devices);
    const auto texts = [&] {
      QStringList out;
      for (QAction* a : devices->actions()) out << (a->isChecked() ? "*" : "") + a->text();
      return out;
    };
    // The answer comes while the list is open already.
    devices->popup(window->mapToGlobal(QPoint(20, 20)));
    QCOMPARE(texts(), QStringList("*As in the system"));
    const std::vector<chobi::core::AudioDevice> all = {{"", "Autoselect device"},
                                                       {"pulse/a", "Speakers & more"},
                                                       {"pulse/b", "Headset"},
                                                       {"alsa/x", "Card"}};
    emit engine->audioDevicesListed(all, "pulse");
    QCOMPARE(texts(), QStringList({"*As in the system", "Speakers && more", "Headset"}));
    devices->actions().at(2)->trigger();
    QCOMPARE(engine->s.audioDevice, std::string("pulse/b"));
    QCOMPARE(window->settings().audioDevice, QString("pulse/b"));
    emit devices->aboutToShow();
    QCOMPARE(texts().last(), QString("*Headset"));

    // Unplugged: the engine goes back by itself, and the choice stays for the next time.
    engine->setAudioDevice({});
    emit devices->aboutToShow();
    QCOMPARE(texts().first(), QString("*As in the system"));
    QCOMPARE(window->settings().audioDevice, QString("pulse/b"));
    devices->actions().first()->trigger();
    QVERIFY(window->settings().audioDevice.isEmpty());
    while (QWidget* popup = QApplication::activePopupWidget()) popup->close();
  }

  void contextMenuOffersTheNeighboursOfAFile() {
    QSignalSpy probed(window, &MainWindow::probeFinished);
    window->openLocation(QCoreApplication::applicationFilePath());
    QVERIFY(probed.wait(5000));
    play();
    withContextMenu([&](GlassMenu* menu) {
      QStringList texts;
      for (QAction* a : menu->actions()) texts << a->text();
      const qsizetype next = texts.indexOf("Next video\tN");
      QVERIFY(next > 0);
      QCOMPARE(texts.at(next + 1), QStringLiteral("Previous video\tP"));
    });
    window->openLocation("https://example.com/video.mp4");  // no folder, no neighbours
    withContextMenu([&](GlassMenu* menu) {
      for (QAction* a : menu->actions()) QVERIFY(!a->text().startsWith("Next video"));
    });
  }

  void contextMenuFullscreenTileWorksByMouseAndKeyboard() {
    withContextMenu([&](GlassMenu* menu) {
      auto* tiles = menu->findChild<chobi::MenuTiles*>();
      QVERIFY(tiles);
      QTest::mouseClick(tiles, Qt::LeftButton, Qt::NoModifier,
                        QPoint(tiles->width() * 3 / 4, tiles->height() / 2));
    });
    QTRY_VERIFY(window->isFullscreen());
    withContextMenu([&](GlassMenu* menu) {
      QTest::keyClick(menu, Qt::Key_Down);  // onto the tiles
      QWidget* tiles = menu->findChild<chobi::MenuTiles*>();
      QTest::keyClick(tiles, Qt::Key_Right);
      QTest::keyClick(tiles, Qt::Key_Return);
    });
    QTRY_VERIFY(!window->isFullscreen());
  }

  void scrollBarIsAHandleOnly() {
    QScrollBar bar(Qt::Vertical);
    bar.resize(bar.sizeHint().width(), 200);
    bar.setRange(0, 300);
    bar.setPageStep(100);
    bar.show();
    QVERIFY(bar.sizeHint().width() <= 12);
    QTest::mouseClick(&bar, Qt::LeftButton, {}, QPoint(5, 195));  // below the handle: a page
    QCOMPARE(bar.value(), 100);
    QTest::mouseClick(&bar, Qt::LeftButton, {}, QPoint(5, 2));
    QCOMPARE(bar.value(), 0);
    QTest::mousePress(&bar, Qt::LeftButton, {}, QPoint(5, 20));
    QTest::mouseMove(&bar, QPoint(5, 1000));
    QCOMPARE(bar.value(), 300);
    QTest::mouseRelease(&bar, Qt::LeftButton, {}, QPoint(5, 1000));
    bar.setRange(0, 1000000000);  // the handle stays large enough to catch
    bar.setValue(1000000000);
    QTest::mousePress(&bar, Qt::LeftButton, {}, QPoint(5, 175));
    QTest::mouseMove(&bar, QPoint(5, -1000));
    QCOMPARE(bar.value(), 0);
    bar.setRange(0, 0);  // nothing to scroll
    bar.repaint();
  }

  void contextMenuFitsOnASmallScreen() {
    play();
    withContextMenu([&](GlassMenu* menu) {
      menu->fitInto(2000);
      const QSize roomy = menu->sizeHint();
      menu->fitInto(roomy.height());
      QCOMPARE(menu->sizeHint(), roomy);
      menu->fitInto(roomy.height() - 1);
      const QSize compact = menu->sizeHint();
      QCOMPARE(compact.width(), roomy.width());
      // A laptop with 1080 lines at 150 %, less the taskbar.
      QVERIFY2(compact.height() <= 1080 / 1.5 - 48, qPrintable(QString::number(compact.height())));
      menu->fitInto(2000);
      QCOMPARE(menu->sizeHint(), roomy);
    });
  }

  void trackMenuOpensAboveTheBarAndSwitches() {
    play();
    QToolButton* audio = button(QStringLiteral("Audio track (A)"));
    QVERIFY(audio);
    QTest::mousePress(audio, Qt::LeftButton);
    auto* menu = qobject_cast<GlassMenu*>(QApplication::activePopupWidget());
    QVERIFY(menu);
    QCOMPARE(menu->actions().size(), 7);  // two tracks, a line, device, delay, boost, night mode
    const int barTop = audio->parentWidget()->mapToGlobal(QPoint(0, 0)).y();
    QVERIFY(menu->geometry().bottom() < barTop);
    menu->actions().at(1)->trigger();
    menu->close();
    QVERIFY(engine->t[1].selected);
    QVERIFY(!audio->isDown());
    QTest::mousePress(audio, Qt::LeftButton);  // the click that closed it doesn't open it again
    QVERIFY(!QApplication::activePopupWidget());
    QTest::mouseRelease(audio, Qt::LeftButton);
    QTest::qWait(120);
    QTest::mousePress(audio, Qt::LeftButton);
    QVERIFY(QApplication::activePopupWidget());
    QApplication::activePopupWidget()->close();
  }

  void openingAMenuAgainLeavesNothingBehind() {
    play();
    engine->t[1].title = "Tom & Jerry\tDub";
    auto* menu = qobject_cast<GlassMenu*>([this] {
      QTest::mousePress(button(QStringLiteral("Audio track (A)")), Qt::LeftButton);
      return QApplication::activePopupWidget();
    }());
    QVERIFY(menu);
    QVERIFY2(menu->actions().at(1)->text().contains("Tom && Jerry Dub"),
             qPrintable(menu->actions().at(1)->text()));
    menu->close();
    const auto objects = [menu] { return menu->findChildren<QObject*>().size(); };
    const auto before = objects();
    for (int i = 0; i < 5; ++i) emit menu->aboutToShow();
    QCOMPARE(objects(), before);
  }

  void subtitleMenuAdjustsDelayAndSizeAndStaysOpen() {
    play();
    engine->s.subtitleDelay = 0.4;
    const auto rows = openSubtitleMenu();
    QCOMPARE(rows.size(), 2);
    chobi::MenuStepper *delay = rows[0], *size = rows[1];
    const auto click = [](chobi::MenuStepper* row, const char* tip) {
      for (QToolButton* b : row->findChildren<QToolButton*>()) {
        if (b->toolTip() != QString::fromUtf8(tip)) continue;
        // Through the window system, as the menu grabs the mouse.
        QTest::mouseClick(row->window()->windowHandle(), Qt::LeftButton, {},
                          b->mapTo(row->window(), b->rect().center()));
      }
    };
    QCOMPARE(delay->value(), QStringLiteral("0.4 s later"));
    QCOMPARE(size->value(), QStringLiteral("100%"));
    QCOMPARE(layoutProblem(delay), QString());
    click(delay, "Earlier (Z)");
    QCOMPARE(delay->value(), QStringLiteral("0.3 s later"));
    click(delay, "Back to normal");
    QCOMPARE(delay->value(), QStringLiteral("Normal"));
    QCOMPARE(engine->s.subtitleDelay, 0.0);
    click(size, "Bigger (+)");
    click(size, "Bigger (+)");
    QCOMPARE(size->value(), QStringLiteral("120%"));
    QCOMPARE(engine->s.subtitleScale, 1.2);

    QWidget* menu = QApplication::activePopupWidget();
    QCOMPARE(menu, size->window());  // still open
    while (!delay->hasFocus()) QTest::keyClick(menu, Qt::Key_Down);
    QTest::keyClick(delay, Qt::Key_Right);
    QCOMPARE(delay->value(), QStringLiteral("0.1 s later"));
    QTest::keyClick(delay, Qt::Key_Down);
    QVERIFY(size->hasFocus());
    QTest::keyClick(size, Qt::Key_Left);
    QCOMPARE(size->value(), QStringLiteral("110%"));
    QTest::keyClick(size, Qt::Key_Return);
    QCOMPARE(size->value(), QStringLiteral("100%"));
    QCOMPARE(QApplication::activePopupWidget(), menu);
    QTest::keyClick(size, Qt::Key_Escape);
    QVERIFY(!QApplication::activePopupWidget());
  }

  void audioMenuHasVolumeBoostAndNightMode() {
    play();
    engine->setVolumeBoost(9);
    const auto open = [&] {
      QTest::mousePress(button(QStringLiteral("Audio track (A)")), Qt::LeftButton);
      return qobject_cast<GlassMenu*>(QApplication::activePopupWidget());
    };
    GlassMenu* menu = open();
    QVERIFY(menu);
    const auto rows = menu->findChildren<chobi::MenuStepper*>();
    QCOMPARE(rows.size(), 2);
    chobi::MenuStepper *delay = rows[0], *boost = rows[1];
    QCOMPARE(delay->value(), QStringLiteral("Normal"));
    QCOMPARE(layoutProblem(delay), QString());
    while (!delay->hasFocus()) QTest::keyClick(menu, Qt::Key_Down);
    QTest::keyClick(delay, Qt::Key_Right);
    QCOMPARE(delay->value(), QStringLiteral("0.05 s later"));
    QTest::keyClick(delay, Qt::Key_Return);
    QCOMPARE(engine->s.audioDelay, 0.0);
    QVERIFY(boost->isEnabled());
    QCOMPARE(boost->value(), QStringLiteral("+9 dB"));
    QCOMPARE(layoutProblem(boost), QString());
    while (!boost->hasFocus()) QTest::keyClick(menu, Qt::Key_Down);
    QTest::keyClick(boost, Qt::Key_Right);
    QTest::keyClick(boost, Qt::Key_Right);
    QCOMPARE(boost->value(), QStringLiteral("+12 dB"));
    QCOMPARE(engine->s.volumeBoost, 12.0);
    QTest::keyClick(boost, Qt::Key_Return);
    QCOMPARE(boost->value(), QStringLiteral("Off"));
    QCOMPARE(QApplication::activePopupWidget(), menu);  // still open

    QAction* night = menu->actions().last();
    QCOMPARE(night->text(), QStringLiteral("Night mode\tD"));
    QVERIFY(night->isCheckable() && !night->isChecked());
    night->trigger();
    QVERIFY(engine->s.nightMode);
    menu->close();
    QTest::qWait(120);
    menu = open();
    QVERIFY(menu);
    QVERIFY(menu->actions().last()->isChecked());
    QVERIFY(menu->actions().at(0)->isChecked());  // the track, too
    menu->close();

    QTest::qWait(120);
    engine->t.clear();  // nothing to choose from, but the rest is for every video
    menu = open();
    QVERIFY(menu);
    QCOMPARE(menu->actions().size(), 6);
    QVERIFY(!menu->findChildren<chobi::MenuStepper*>()[0]->isEnabled());  // no sound to delay
    QVERIFY(menu->findChildren<chobi::MenuStepper*>()[1]->isEnabled());
    menu->close();
  }

  void speedMenuShowsTheKeys() {
    engine->setSpeed(1.5);
    QTest::mousePress(button(QStringLiteral("Playback speed")), Qt::LeftButton);
    auto* menu = qobject_cast<GlassMenu*>(QApplication::activePopupWidget());
    QVERIFY(menu);
    const auto texts = [menu] {
      QStringList out;
      for (QAction* a : menu->actions()) out << a->text().remove(QChar(0x00D7));
      return out.mid(0, out.indexOf(QString()));  // up to the line
    };
    QCOMPARE(texts(), (QStringList{"0.5", "0.75", "1\t\\", "1.25\t[", "1.5", "1.75\t]", "2"}));
    engine->setSpeed(0.75);
    emit menu->aboutToShow();
    QCOMPARE(texts(), (QStringList{"0.5\t[", "0.75", "1\t]  \\", "1.25", "1.5", "1.75", "2"}));
    engine->setSpeed(2);  // no faster one
    emit menu->aboutToShow();
    QCOMPARE(texts().last(), QStringLiteral("2"));
    QVERIFY(!menu->actions().last()->isEnabled());  // no video
    menu->close();

    chobi::core::Track video = track(1, chobi::core::TrackType::Video, "", true);
    engine->t = {video};
    engine->s.paused = true;
    engine->finishLoading(100);
    emit menu->aboutToShow();
    QCOMPARE(menu->actions().last()->text(), QStringLiteral("Previous frame\t,"));
    menu->actions().last()->trigger();
    menu->actions().at(menu->actions().size() - 2)->trigger();
    QCOMPARE(engine->steps, (std::vector<int>{-1, 1}));
  }

  void secondSubtitleMenu() {
    using chobi::core::TrackType;
    play();
    const auto entry = [this] {
      QTest::qWait(120);
      openSubtitleMenu();
      auto* menu = qobject_cast<GlassMenu*>(QApplication::activePopupWidget());
      QAction* found = nullptr;
      for (QAction* a : menu->actions()) {
        if (a->text().startsWith("Second subtitle")) found = a;
      }
      menu->close();
      return found;
    };
    QVERIFY(!entry());  // there is only one
    engine->t.push_back(track(2, TrackType::Subtitle, "eng", false));
    engine->t.push_back(track(3, TrackType::Subtitle, "fre", false));
    engine->t.back().codec = "hdmv_pgs_subtitle";
    QAction* second = entry();
    QVERIFY(second && second->isEnabled());
    QMenu* menu = second->menu();
    emit menu->aboutToShow();
    QCOMPARE(menu->actions().size(), 2);  // Off and English: neither the first one nor pictures
    QVERIFY(menu->actions()[0]->isChecked());
    menu->actions()[1]->trigger();
    QVERIFY(engine->t[3].secondary);
    QCOMPARE(window->osdText(), QStringLiteral("Second subtitle: English · AAC"));
    QCOMPARE(window->settings().secondSubtitleLanguage, QStringLiteral("en"));
    second = entry();
    QCOMPARE(second->text(), QStringLiteral("Second subtitle\tEnglish"));
    emit menu->aboutToShow();
    QVERIFY(menu->actions()[1]->isChecked());
    menu->actions()[0]->trigger();
    QVERIFY(!engine->t[3].secondary);
    engine->setSubtitlesVisible(false);
    QVERIFY(!entry()->isEnabled());
  }

  void banglaInterface() {
    const QString settings = QString::fromUtf8(u8"সেটিংস"), cancel = QString::fromUtf8(u8"বাতিল");
    play();
    UpdateBar update;
    update.showAvailable("1.2.3", true);
    update.resize(900, 56);
    QVERIFY(button(QStringLiteral("Settings")));
    // Chosen in the dialog.
    QTimer::singleShot(200, this, [&] {
      auto* dialog = window->findChild<chobi::SettingsDialog*>();
      QVERIFY(dialog);
      auto* language = dialog->findChild<QPushButton*>("language");
      QCOMPARE(language->text(), QStringLiteral("As in the system"));
      QTimer::singleShot(100, this, [&] {
        auto* menu = qobject_cast<GlassMenu*>(QApplication::activePopupWidget());
        QVERIFY(menu);
        QCOMPARE(menu->actions().size(), 3);
        QVERIFY(menu->actions()[0]->isChecked());
        menu->setActiveAction(menu->actions()[2]);
        QTest::keyClick(menu, Qt::Key_Return);
      });
      language->click();
      QCOMPARE(language->text(), QString::fromUtf8(u8"বাংলা"));
      dialog->findChild<QPushButton*>("ok")->click();
    });
    window->openSettings();
    QCOMPARE(window->settings().uiLanguage, QStringLiteral("bn"));

    QTRY_VERIFY(button(settings) && !button(QStringLiteral("Settings")));
    QCOMPARE(update.text(), QString::fromUtf8(u8"Chobi 1.2.3 এসেছে।"));
    window->showMessage(chobi::core::tr("Muted"));
    QCOMPARE(window->osdText(), QString::fromUtf8(u8"শব্দ বন্ধ"));
    NextEpisodeBar next;
    next.start("Show S01E02");
    // In the font that comes with Chobi, whatever the system has.
    QTextLayout bangla(settings, chobi::theme::font(14));
    bangla.beginLayout();
    bangla.createLine();
    bangla.endLayout();
    QStringList fonts;
    for (const QGlyphRun& run : bangla.glyphRuns()) fonts << run.rawFont().familyName();
    QVERIFY2(!fonts.isEmpty() && fonts.filter("Anek Bangla").size() == fonts.size(),
             qPrintable(fonts.join(", ") + " of " +
                        QFontDatabase::families().filter("Anek").join(", ")));
    // From less than the smallest window gives it: another font may need more.
    for (int width = 300; width <= 1400; width += 19) {
      update.resize(width, update.preferredHeight(width));
      next.resize(next.preferredSize(width));
      for (const QWidget* bar : {static_cast<QWidget*>(&update), static_cast<QWidget*>(&next)}) {
        const QString problem = layoutProblem(bar);
        QVERIFY2(problem.isEmpty(),
                 qPrintable(QStringLiteral("%1 px: %2").arg(width).arg(problem)));
      }
    }
    withContextMenu([&](GlassMenu* menu) {
      QStringList texts;
      for (QAction* a : menu->actions()) texts << a->text();
      QVERIFY2(texts.contains(QString::fromUtf8(u8"অডিও\tবাংলা")), qPrintable(texts.join('|')));
      QVERIFY(texts.contains(QString::fromUtf8(u8"স্ক্রিনশট\tC")));  // the shortcut stays
    });

    AppSettings english = window->settings();
    english.uiLanguage = "en";
    window->applySettings(english);
    QTRY_VERIFY(button(QStringLiteral("Settings")) && !button(settings));
    QCOMPARE(update.text(), QStringLiteral("Chobi 1.2.3 is available."));
  }

  void subtitleMenuWithoutSubtitlesHasNothingToAdjust() {
    play();
    engine->t.pop_back();
    const auto rows = openSubtitleMenu();
    QCOMPARE(rows.size(), 2);
    QVERIFY(!rows[0]->isEnabled() && !rows[1]->isEnabled());
    QApplication::activePopupWidget()->close();
  }

  void settingsSwitchesByMouseAnywhereOnTheRow() {
    QTimer::singleShot(200, this, [&] {
      auto* dialog = window->findChild<chobi::SettingsDialog*>();
      QVERIFY(dialog);
      auto* volume = dialog->findChild<QCheckBox*>("rememberVolume");
      auto* resume = dialog->findChild<QCheckBox*>("resumePlayback");
      QTest::mouseClick(volume, Qt::LeftButton, {}, QPoint(volume->width() - 10, volume->height() / 2));
      QTest::mouseClick(resume, Qt::LeftButton, {}, QPoint(20, resume->height() / 2));
      QTest::qWait(50);
      QCOMPARE(surface->regions.size(), std::size_t{0});  // the drop hint hides the picture
      QTest::keyClick(dialog, Qt::Key_Return);            // OK is the default button
    });
    window->openSettings();
    QVERIFY(!window->settings().rememberVolume);
    QVERIFY(!window->settings().resumePlayback);

    QTimer::singleShot(200, this, [&] {
      auto* dialog = window->findChild<chobi::SettingsDialog*>();
      QVERIFY(dialog);
      dialog->findChild<QCheckBox*>("rememberVolume")->click();
      dialog->findChild<QToolButton*>("closeSettings")->click();  // like Cancel
    });
    window->openSettings();
    QVERIFY(!window->settings().rememberVolume);
  }

  // With everything that some system offers.
  void settingsFitInBothLanguages() {
    for (const char* language : {"en", "bn"}) {
      chobi::applyUiLanguage(QLatin1String(language));
      chobi::SettingsDialog dialog(AppSettings{}, {true, true, true});
      dialog.fitInto(720);  // a screen of 768 pixels
      dialog.show();
      QVERIFY(QTest::qWaitForWindowExposed(&dialog));
      if (qEnvironmentVariableIsSet("CHOBI_SHOTS")) {
        dialog.grab().save(qEnvironmentVariable("CHOBI_SHOTS") + "/settings-" + language + ".png");
      }
      QVERIFY2(dialog.height() <= 720, qPrintable(QString::number(dialog.height())));
      for (const QWidget* w : dialog.findChildren<QWidget*>()) {
        if (!qobject_cast<const QLabel*>(w) && !qobject_cast<const QAbstractButton*>(w)) continue;
        if (!w->isVisible()) continue;
        const bool wraps = w->hasHeightForWidth();
        const QString what = w->property("text").toString();
        QVERIFY2(w->height() >= (wraps ? w->heightForWidth(w->width()) : w->minimumSizeHint().height()),
                 qPrintable(what));
        QVERIFY2(wraps || w->width() >= w->sizeHint().width(), qPrintable(what));
        const QRect place(w->mapTo(&dialog, QPoint()), w->size());
        QVERIFY2(dialog.rect().contains(place), qPrintable(what));
      }
    }
    chobi::applyUiLanguage(QStringLiteral("en"));
  }

  void playButtonShowsWhatAClickDoes() {
    QToolButton* play = button(QStringLiteral("Play/Pause (Space)"));
    const auto picture = [play] { return play->icon().pixmap(QSize(24, 24), 1.0).toImage(); };
    const QImage idle = picture();
    engine->finishLoading(100);  // starts playing at once; the engine reports no change
    const QImage playing = picture();
    QVERIFY(playing != idle);
    engine->setPaused(true);
    QCOMPARE(picture(), idle);
    engine->setPaused(false);
    QCOMPARE(picture(), playing);
    emit engine->fileFailed("gone");
    QCOMPARE(picture(), idle);
  }

  void surfaceKnowsWhatLiesUnderGlass() {
    QTest::qWait(20);
    QVERIFY(surface->regions.empty());  // nothing playing: no picture to blur
    play();
    QTRY_COMPARE(surface->regions.size(), std::size_t{1});
    const QWidget* bar = window->findChild<ControlsBar*>();
    QCOMPARE(surface->regions[0].rect, QRectF(bar->geometry()));
    QCOMPARE(surface->regions[0].radius, 28.0);
    window->showMessage("Volume 50%");
    QTRY_COMPARE(surface->regions.size(), std::size_t{2});
    withContextMenu([&](GlassMenu*) { QCOMPARE(surface->regions.size(), std::size_t{3}); });
    window->resize(700, 500);
    QTRY_COMPARE(surface->regions[0].rect, QRectF(bar->geometry()));
    auto* slider = window->findChild<chobi::SeekSlider*>();
    QTest::mouseMove(window->windowHandle(), slider->mapTo(window, slider->rect().center()));
    const QWidget* hint = window->findChild<chobi::SeekHint*>();
    QTRY_VERIFY(hint->isVisible());
    QTRY_VERIFY(std::any_of(surface->regions.begin(), surface->regions.end(), [&](const auto& r) {
      return r.rect == QRectF(hint->geometry()) && r.radius == hint->height() / 2.0;
    }));
    emit engine->fileFailed("gone");
    QTRY_VERIFY(surface->regions.empty());
  }

  void subtitlesStayAboveTheControls() {
    play();
    QVERIFY(engine->subtitleFloor < 100);
    const int wide = engine->subtitleFloor;
    window->resize(500, 340);  // two rows on a low window: further up
    QTRY_VERIFY(engine->subtitleFloor < wide);
    engine->setPaused(false);
    QTRY_VERIFY_WITH_TIMEOUT(!window->controlsVisible(), 5000);
    QCOMPARE(engine->subtitleFloor, 100);
  }
};

QTEST_MAIN(LookTest)
#include "test_look.moc"
