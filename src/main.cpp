// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <clocale>
#include <cstdio>
#include <memory>
#include <string_view>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QMessageBox>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QThreadPool>
#include <QTimer>

#include "app/AppEntry.h"
#include "app/Background.h"
#include "app/Bench.h"
#include "app/MainWindow.h"
#include "app/MediaControls.h"
#include "app/MediaPath.h"
#include "app/ResumeService.h"
#include "app/Settings.h"
#include "app/SingleInstance.h"
#include "app/StayOnTop.h"
#include "app/Theme.h"
#include "app/UiText.h"
#include "app/Updater.h"
#include "app/WakeLock.h"
#include "app/WarmUp.h"
#include "core/Language.h"
#include "core/Text.h"
#include "engine/MpvEngine.h"
#include "engine/MpvVideoWidget.h"
#include "engine/PipeWire.h"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

// Subtitle language preference: CHOBI_SUBTITLE_LANGS="bn,en" overrides the system UI
// languages; English is always the final fallback.
std::vector<std::string> preferredLanguages() {
  QStringList sources;
  const QString env = qEnvironmentVariable("CHOBI_SUBTITLE_LANGS");
  sources = env.isEmpty() ? QLocale::system().uiLanguages() : env.split(QLatin1Char(','));
  sources << QStringLiteral("en");

  std::vector<std::string> out;
  for (const QString& s : sources) {
    const std::string code = chobi::core::normalizeLanguage(s.trimmed().toStdString());
    if (!code.empty() && std::find(out.begin(), out.end(), code) == out.end()) out.push_back(code);
  }
  return out;
}

QString bundledFontsDir() {
  const QString appDir = QCoreApplication::applicationDirPath();
  for (const QString& candidate :
       {appDir + QStringLiteral("/fonts"), appDir + QStringLiteral("/../share/chobi/fonts")}) {
    if (QDir(candidate).exists()) return QDir::cleanPath(candidate);
  }
  return {};
}

void printUsage() {
  std::printf(
      "Usage: chobi [--version] [--new-window] [FILE | FOLDER | URL]...\n\n"
      "Chobi " CHOBI_VERSION
      " - a lightweight video player.\n"
      "A video opened while Chobi is running plays in that window; --new-window opens\n"
      "a separate one.\n"
      "Environment: CHOBI_SUBTITLE_LANGS=bn,en  CHOBI_MPV_LOG=1  CHOBI_BENCH=1\n");
}

}  // namespace

int main(int argc, char* argv[]) {
  chobi::bench::start();
#ifdef Q_OS_WIN
  // Explorer starts Chobi in the video's folder, and Windows looks for libraries in the current
  // folder too. A DLL that was downloaded along with a video must never be loaded.
  SetDllDirectoryW(L"");
  // Otherwise Qt first opens a trial window to choose between OpenGL drivers. Chobi has only one to
  // choose from: it comes without Qt's software OpenGL.
  QCoreApplication::setAttribute(Qt::AA_UseDesktopOpenGL);
#endif
  // Set by the launcher (file manager, desktop) on Wayland. Read it before Qt can use it.
  const QByteArray activationToken = qgetenv("XDG_ACTIVATION_TOKEN");

  // Answer --version/--help without starting a GUI (also used to smoke-test packages).
  for (int i = 1; i < argc; ++i) {
    const std::string_view a = argv[i];
    if (a == "--") break;
    if (a == "--version" || a == "-v") {
      std::printf("Chobi %s\n", CHOBI_VERSION);
      return 0;
    }
    if (a == "--help" || a == "-h") {
      printUsage();
      return 0;
    }
  }

#if defined(Q_OS_LINUX)
  // VA-API zero-copy needs EGL. Wayland always uses EGL; make X11 do the same.
  if (qEnvironmentVariableIsEmpty("QT_XCB_GL_INTEGRATION")) {
    qputenv("QT_XCB_GL_INTEGRATION", "xcb_egl");
  }
#endif
  chobi::avoidMissingPipeWire();
  QSurfaceFormat format = QSurfaceFormat::defaultFormat();
  format.setDepthBufferSize(0);
  format.setStencilBufferSize(0);
  format.setSwapInterval(1);
  QSurfaceFormat::setDefaultFormat(format);

  QCoreApplication::setApplicationName(QStringLiteral("Chobi"));  // part of the settings' path
  auto settingsStore = std::make_shared<chobi::SettingsStore>(
      QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
      QStringLiteral("/settings.ini"));
#if defined(Q_OS_LINUX)
  const bool choosesPlatform = qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM");
  if (settingsStore->load().aboveOnWayland) chobi::startThroughXWayland();
#endif
  QApplication app(argc, argv);
#if defined(Q_OS_LINUX)
  // A Chobi that this one starts, after an update, decides anew.
  if (choosesPlatform) qunsetenv("QT_QPA_PLATFORM");
#endif
  chobi::bench::mark("qapp-created");
  // Qt's Wayland backend emulates swap interval 1 by blocking the GUI thread until the frame
  // callback of the previous commit. The OSD and controls repaint in commits of their own, so
  // after a seek the new video frame often waited one or two extra refreshes behind them.
  // Wayland compositors never tear and show the newest buffer each refresh: commit at once.
  // X11 keeps vsync because it can tear.
  if (QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
    format.setSwapInterval(0);
    QSurfaceFormat::setDefaultFormat(format);
  }
  QApplication::setApplicationVersion(QStringLiteral(CHOBI_VERSION));
  QApplication::setDesktopFileName(QStringLiteral("io.github.dev_taosif_net.Chobi"));
  chobi::theme::apply(app);
  // libmpv refuses to start unless numbers are formatted the C way.
  std::setlocale(LC_NUMERIC, "C");

  QStringList locations;
  bool newWindow = false;
  const QStringList args = QApplication::arguments();
  bool endOfOptions = false;
  for (int i = 1; i < args.size(); ++i) {
    const QString& a = args.at(i);
    if (!endOfOptions && a == QLatin1String("--")) {
      endOfOptions = true;
    } else if (!endOfOptions && a == QLatin1String("--new-window")) {
      newWindow = true;
    } else if (!endOfOptions && a.startsWith(QLatin1Char('-'))) {
      std::fprintf(stderr, "chobi: ignoring unknown option %s\n", qPrintable(a));
    } else if (!a.isEmpty()) {
      const std::optional<chobi::MediaSource> source = chobi::mediaSourceFromArgument(a);
      locations << (source ? source->location : a);
    }
  }

  // Chobi already running: it plays the video (relative paths resolved here, where they were
  // typed) and comes to the front, and this process ends before starting an engine. Benchmarks
  // always measure a fresh process.
  const bool singleInstance = !newWindow && !chobi::bench::enabled();
  chobi::InstanceServer instance(chobi::defaultInstanceName());
  if (singleInstance) {
    if (chobi::forwardToRunningInstance(chobi::defaultInstanceName(),
                                        {locations, activationToken})) {
      return 0;
    }
    instance.listen();  // requests that arrive before the window exists wait for exec()
  }

  chobi::AudioWarmUp audio;
  if (!locations.isEmpty()) audio.start();

  const std::vector<std::string> languages = preferredLanguages();
  // One small INI read at startup; every later write happens on the thread pool.
  const chobi::AppSettings settings = settingsStore->load();
  chobi::applyUiLanguage(settings.uiLanguage);

  chobi::MpvEngine::Options options;
  options.initialVolume = settings.startupVolume();
  options.initialSubtitleScale = settings.subtitleScale;
  options.initialSubtitleLook = settings.subtitleLook;
  options.initialAudioDevice = settings.audioDevice.toStdString();
  options.fontsDir = bundledFontsDir();
  // Bengali and Latin in one face; other scripts fall back to the system's fonts.
  if (QFile::exists(options.fontsDir + QStringLiteral("/AnekBangla-SemiBold.ttf"))) {
    options.subtitleFont = QStringLiteral("Anek Bangla SemiBold");
  }
  options.verboseLog = qEnvironmentVariableIntValue("CHOBI_MPV_LOG") == 1;
  for (const std::string& l : languages) options.preferredLanguages << QString::fromStdString(l);

  auto engine = std::make_unique<chobi::MpvEngine>(options);
  if (!engine->isValid()) {
    QMessageBox::critical(
        nullptr, QStringLiteral("Chobi"),
        QString::fromStdString(chobi::core::tr("The playback engine could not start.")) +
            QStringLiteral("\n\n") + engine->initError());
    return 1;
  }
  chobi::bench::mark("engine-ready");

  const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  auto resume = std::make_shared<chobi::ResumeService>(dataDir + QStringLiteral("/resume.tsv"));
  // Drop saved positions of videos deleted since the last run (expired ones go on load).
  chobi::Updater updater(chobi::Updater::defaultConfig());
  chobi::background::checks().start([resume, downloads = updater.downloadDir()] {
    resume->pruneDeletedVideos();
    chobi::Updater::removeOldDownloads(downloads);
  });
  const std::unique_ptr<chobi::WakeLock> wakeLock = chobi::WakeLock::create();
  const std::unique_ptr<chobi::MediaControls> mediaControls = chobi::MediaControls::create();

  int rc = 0;
  {
    auto* video = new chobi::MpvVideoWidget(engine.get());
    chobi::MainWindow::Services services{
        resume, settingsStore, settings, languages, &updater,
        instance.isListening() ? &instance : nullptr, wakeLock.get()};
    services.mediaControls = mediaControls.get();
    if (const auto places = chobi::AppEntry::defaultPlaces(); !places.appImage.isEmpty()) {
      services.appEntry = std::make_shared<chobi::AppEntry>(places);
    }
    chobi::MainWindow window(engine.get(), video, services);

    QObject::connect(engine.get(), &chobi::PlayerEngine::playbackRestarted, &window,
                     [&audio] { audio.release(); });
    QObject::connect(engine.get(), &chobi::PlayerEngine::fileFailed, &window,
                     [&audio] { audio.release(); });

    if (chobi::bench::enabled()) {
      // Startup timeline for bench/run_bench.py.
      auto armed = std::make_shared<bool>(false);
      QObject::connect(engine.get(), &chobi::PlayerEngine::fileLoaded, &window,
                       [] { chobi::bench::mark("file-loaded"); });
      QObject::connect(engine.get(), &chobi::PlayerEngine::playbackRestarted, &window,
                       [armed] { *armed = true; });
      QObject::connect(video, &chobi::MpvVideoWidget::framePainted, &window, [armed, &engine] {
        if (!*armed) return;
        *armed = false;
        chobi::bench::mark("first-frame-painted");
        std::fprintf(stderr, "[bench] hwdec %s volume %.0f\n",
                     engine->state().hwdec.empty() ? "no" : engine->state().hwdec.c_str(),
                     engine->state().volume);
        if (chobi::bench::quitAfterFirstFrame()) QTimer::singleShot(0, qApp, &QApplication::quit);
      });
      QObject::connect(engine.get(), &chobi::PlayerEngine::fileFailed, &window,
                       [](const QString& m) {
                         std::fprintf(stderr, "[bench] error %s\n", qPrintable(m));
                         if (chobi::bench::quitAfterFirstFrame()) QApplication::exit(2);
                       });
    }

    window.show();
    chobi::bench::mark("window-shown");
    if (!locations.isEmpty()) window.openLocations(locations);
    rc = QApplication::exec();
    resume->stopPruning();
  }  // the window (and mpv's render context) must go before the engine
  engine.reset();
  return rc;
}
