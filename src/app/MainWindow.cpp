// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/MainWindow.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScreen>
#include <QThreadPool>
#include <QWheelEvent>
#include <QWidgetAction>
#include <QWindow>

#include "app/AppEntry.h"
#include "app/Background.h"
#include "app/BijoySubtitles.h"
#include "app/ContinueList.h"
#include "app/ControlsBar.h"
#include "app/FullscreenTransition.h"
#include "app/GlassMenu.h"
#include "app/GlassPanel.h"
#include "app/Icons.h"
#include "app/MediaControls.h"
#include "app/MediaPath.h"
#include "app/MediaSession.h"
#include "app/NextEpisodeBar.h"
#include "app/PlaybackAwake.h"
#include "app/QueueDialog.h"
#include "app/ResumeService.h"
#include "app/Screenshots.h"
#include "app/SeekHint.h"
#include "app/SeekSlider.h"
#include "app/SettingsDialog.h"
#include "app/ShortcutsDialog.h"
#include "app/SingleInstance.h"
#include "app/StageView.h"
#include "app/StartScreen.h"
#include "app/StayOnTop.h"
#include "app/Theme.h"
#include "app/TitleBar.h"
#include "app/UiText.h"
#include "app/UnfinishedVideos.h"
#include "app/UpdateBar.h"
#include "app/Updater.h"
#include "core/Chapter.h"
#include "core/Language.h"
#include "core/MediaFormats.h"
#include "core/MiniPlayer.h"
#include "core/PictureFit.h"
#include "core/PlaybackSpeed.h"
#include "core/ResumeStore.h"
#include "core/SubtitleFinder.h"
#include "core/SubtitleLook.h"
#include "core/Text.h"
#include "core/TimeFormat.h"
#include "core/TrackLabel.h"
#include "engine/PlayerEngine.h"

namespace chobi {
namespace {

constexpr int kControlsHideMs = 2500;
constexpr int kOsdMs = 1500;
constexpr int kBarGap = 10;  // between the bars at the top
constexpr int kLoadingIndicatorDelayMs = 300;
constexpr int kStartPatienceMs = 500;  // for slow drives; more than UnfinishedVideos::kPatienceMs
constexpr int kAutoUpdateCheckDelayMs = 15000;  // well after startup and the first video
constexpr qint64 kAutoUpdateCheckInterval = 24 * 60 * 60;
constexpr int kMaxChapterTextWidth = 320;
constexpr int kMaxDeviceTextWidth = 140;
constexpr int kSleepMinutes[] = {15, 30, 45, 60, 90};
constexpr int kEndPauseMs = 500;  // mpv pauses within this time around the end of a video

core::Key toCoreKey(int key) {
  switch (key) {
    case Qt::Key_Left: return core::Key::Left;
    case Qt::Key_Right: return core::Key::Right;
    case Qt::Key_Up: return core::Key::Up;
    case Qt::Key_Down: return core::Key::Down;
    case Qt::Key_Space: return core::Key::Space;
    case Qt::Key_Return:
    case Qt::Key_Enter: return core::Key::Enter;  // main and numpad Enter
    case Qt::Key_Escape: return core::Key::Escape;
    case Qt::Key_Backspace: return core::Key::Backspace;
    case Qt::Key_BracketLeft: return core::Key::BracketLeft;
    case Qt::Key_BracketRight: return core::Key::BracketRight;
    case Qt::Key_Backslash: return core::Key::Backslash;
    case Qt::Key_Comma: return core::Key::Comma;
    case Qt::Key_Period: return core::Key::Period;
    case Qt::Key_A: return core::Key::A;
    case Qt::Key_C: return core::Key::C;
    case Qt::Key_D: return core::Key::D;
    case Qt::Key_F: return core::Key::F;
    case Qt::Key_I: return core::Key::I;
    case Qt::Key_J: return core::Key::J;
    case Qt::Key_K: return core::Key::K;
    case Qt::Key_L: return core::Key::L;
    case Qt::Key_M: return core::Key::M;
    case Qt::Key_N: return core::Key::N;
    case Qt::Key_O: return core::Key::O;
    case Qt::Key_P: return core::Key::P;
    case Qt::Key_Q: return core::Key::Q;
    case Qt::Key_R:
      return core::Key::R;
    case Qt::Key_S: return core::Key::S;
    case Qt::Key_T: return core::Key::T;
    case Qt::Key_U:
      return core::Key::U;
    case Qt::Key_V: return core::Key::V;
    case Qt::Key_W: return core::Key::W;
    case Qt::Key_PageUp: return core::Key::PageUp;
    case Qt::Key_PageDown: return core::Key::PageDown;
    case Qt::Key_X: return core::Key::X;
    case Qt::Key_Question:
      return core::Key::Question;
    case Qt::Key_F1:
      return core::Key::F1;
    case Qt::Key_Z: return core::Key::Z;
    case Qt::Key_Plus:  // main and numpad
    case Qt::Key_Equal: return core::Key::Plus;
    case Qt::Key_Minus: return core::Key::Minus;
    case Qt::Key_MediaPlay:  // what Qt on Linux calls the play/pause key
    case Qt::Key_MediaTogglePlayPause: return core::Key::MediaPlayPause;
    case Qt::Key_MediaPause: return core::Key::MediaPause;
    case Qt::Key_MediaStop: return core::Key::MediaStop;
    case Qt::Key_MediaNext: return core::Key::MediaNext;
    case Qt::Key_MediaPrevious: return core::Key::MediaPrevious;
    default: return core::Key::Unknown;
  }
}

// A Bangla, Arabic or Russian layout has no letters for the shortcuts. There the key counts that
// has the letter on a US keyboard, where many such keyboards also print it.
core::Key pressedKey(const QKeyEvent& event) {
  const core::Key key = toCoreKey(event.key());
  constexpr int kLatinEnd = 0x250;  // é or ß are letters of their own: no shortcut
  const bool named = event.key() >= Qt::Key_Escape && event.key() != Qt::Key_unknown;
  if (key != core::Key::Unknown || named || (event.key() > 0 && event.key() < kLatinEnd)) {
    return key;
  }
#ifdef Q_OS_WIN
  return core::keyAtPlace(event.nativeScanCode());
#else
  constexpr quint32 kXkbOffset = 8;  // X11 and Wayland count from there
  const quint32 code = event.nativeScanCode();
  return code > kXkbOffset ? core::keyAtPlace(code - kXkbOffset) : core::Key::Unknown;
#endif
}

core::KeyModifiers toCoreModifiers(Qt::KeyboardModifiers m) {
  // KeypadModifier is ignored so numpad arrows behave like the arrow keys.
  return {m.testFlag(Qt::ControlModifier), m.testFlag(Qt::ShiftModifier),
          m.testFlag(Qt::AltModifier), m.testFlag(Qt::MetaModifier)};
}

// Stock mpv's key repeat (input-ar-delay, input-ar-rate). It ignores the desktop setting.
constexpr int kSeekRepeatDelayMs = 200;
constexpr int kSeekRepeatRate = 40;  // per second

bool isSeek(core::Action a) {
  return a == core::Action::SeekForward || a == core::Action::SeekBackward;
}

// Keys that follow the desktop's key repeat. Seek keys repeat on mpv's timing instead.
bool repeatable(core::Action a) {
  switch (a) {
    case core::Action::VolumeUp:
    case core::Action::VolumeDown:
    case core::Action::SubtitlesEarlier:
    case core::Action::SubtitlesLater:
    case core::Action::SubtitlesBigger:
    case core::Action::SubtitlesSmaller:
    case core::Action::AudioEarlier:
    case core::Action::AudioLater:
    case core::Action::NextFrame:
    case core::Action::PreviousFrame: return true;
    default: return false;
  }
}

QString extensionFilter(const std::vector<std::string_view>& exts) {
  QStringList patterns;
  for (std::string_view e : exts) {
    patterns << QStringLiteral("*.") + QString::fromLatin1(e.data(), static_cast<int>(e.size()));
  }
  return patterns.join(QLatin1Char(' '));
}

QString signedText(int value) {
  return value > 0 ? QLatin1Char('+') + QString::number(value) : QString::number(value);
}

QString speedText(double speed) { return QString::fromStdString(core::speedText(speed)); }

// Text from a file in a menu, where "&" would mark a shortcut and a tab start the right column.
QString menuText(const std::string& text) {
  return QString::fromStdString(text)
      .replace(QLatin1Char('&'), QLatin1String("&&"))
      .replace(QLatin1Char('\t'), QLatin1Char(' '));
}

// The desktop may show the title to anyone, even on the lock screen. A stream without a title of its
// own is named by (a part of) its address, which can hold a password or an access token.
QString titleToShare(const QString& title, const QString& location, bool isFile) {
  const auto isVideoName = [](const QString& name) {
    return core::isVideoExtension(QFileInfo(name).suffix().toLower().toStdString());
  };
  if (isFile && isVideoName(location)) return title;
  // A playlist plays other addresses than its own. "film.mkv?token=..." is the end of one, while a
  // question ends there or goes on after a space.
  static const QRegularExpression query(QStringLiteral("\\?[\\w%&=-].*$"),
                                        QRegularExpression::UseUnicodePropertiesOption |
                                            QRegularExpression::DotMatchesEverythingOption);
  const QString name = QString(title).remove(query);
  if (isFile) return name.isEmpty() ? QFileInfo(location).fileName() : name;
  if (!name.isEmpty() && !location.contains(title) &&
      !QUrl::fromPercentEncoding(location.toUtf8()).contains(title)) {
    return name;
  }
  // The last part of an address can itself be the secret: rtmp://host/live/KEY
  const QUrl url(location);
  return isVideoName(url.fileName()) ? url.fileName() : url.host();
}

// How much earlier or later the subtitles or the sound come.
QString delayText(double seconds, int decimals) {
  if (seconds == 0) return MainWindow::tr("Normal");
  const QString amount = QString::number(std::fabs(seconds), 'f', decimals);
  return seconds < 0 ? MainWindow::tr("%1 s earlier").arg(amount)
                     : MainWindow::tr("%1 s later").arg(amount);
}

// Empties a menu that is about to be filled again. QMenu::clear() alone would leave the group of
// the old choices behind, one more each time the menu opens.
QActionGroup* startOver(QMenu* menu) {
  delete menu->findChild<QActionGroup*>(QString(), Qt::FindDirectChildrenOnly);
  menu->clear();
  return new QActionGroup(menu);
}

// A choice in a track or speed menu; the current one stands out.
QAction* addChoice(QMenu* menu, QActionGroup* group, const QString& text, bool current) {
  QAction* action = menu->addAction(text);
  action->setCheckable(true);
  action->setChecked(current);
  if (current) action->setFont(theme::font(14, QFont::Medium));
  group->addAction(action);
  return action;
}

// What a menu entry has room for.
QString languageOf(const core::Track& t) {
  const std::string language = core::languageDisplayName(core::normalizeLanguage(t.language));
  return language.empty() ? MainWindow::tr("Track %1").arg(t.id) : menuText(core::tr(language));
}

bool isPlayable(const QUrl& url) {
  const std::optional<MediaSource> source = mediaSourceFromUrl(url);
  return source && (!source->isLocalFile ||
                    core::isVideoExtension(lowerSuffix(source->location).toStdString()));
}

core::Box toBox(const QRect& r) { return {r.x(), r.y(), r.width(), r.height()}; }

QRect toRect(const core::Box& b) { return {b.x, b.y, b.width, b.height}; }

constexpr QSize kMinimumSize(360, 220);

// A file made for a screenshot or clip. Goes again unless somebody takes the path out, also when
// the window closes first and nobody ever hears of it.
struct EmptyFile {
  QString path;
  explicit EmptyFile(QString p) : path(std::move(p)) {}
  EmptyFile(EmptyFile&& other) noexcept : path(std::exchange(other.path, {})) {}
  ~EmptyFile() {
    if (path.isEmpty()) return;
    background::saves().start([path = path] { QFile::remove(path); });
  }
};

// Dims the window behind an open dialog.
class Veil final : public QWidget {
 public:
  explicit Veil(QWidget* parent) : QWidget(parent) {
    setGeometry(parent->rect());
    show();
    raise();
  }

 protected:
  void paintEvent(QPaintEvent*) override { QPainter(this).fillRect(rect(), theme::kVeil); }
};

}  // namespace

struct MainWindow::Mailbox {
  QMutex mutex;
  MainWindow* window;  // null once it is gone
};

MainWindow::MainWindow(PlayerEngine* engine, QWidget* videoSurface, Services services,
                       QWidget* parent)
    : QWidget(parent),
      mailbox_(new Mailbox{{}, this}),
      engine_(engine),
      video_(videoSurface),
      resume_(std::move(services.resume)),
      settingsStore_(std::move(services.settingsStore)),
      settings_(services.settings),
      preferredLanguages_(std::move(services.preferredLanguages)),
      controller_(*engine, *this),
      updater_(services.updater),
      instance_(services.instance),
      mediaControls_(services.mediaControls),
      sleepMinuteMs_(services.sleepMinuteMs),
      screenshotFolder_(std::move(services.screenshotFolder)),
      clipFolder_(std::move(services.clipFolder)),
      appEntry_(std::move(services.appEntry)) {
  setWindowTitle(QStringLiteral("Chobi"));
  setAcceptDrops(true);
  setFocusPolicy(Qt::StrongFocus);
  setMouseTracking(true);
  setMinimumSize(kMinimumSize);
  setAutoFillBackground(true);
  QPalette pal = palette();
  pal.setColor(QPalette::Window, Qt::black);
  setPalette(pal);

  video_->setParent(this);
  video_->setFocusPolicy(Qt::NoFocus);
  video_->setMouseTracking(true);

  stage_ = new StageView(this);
  stage_->showIdle();
  unfinished_ = new UnfinishedVideos(this);
  continueList_ = new ContinueList(this);
  openButton_ = new OpenButton(this);
  controls_ = new ControlsBar(this);
  titleBar_ = new TitleBar(this);
  titleBar_->setTitle(windowTitle());
  titleBar_->hide();
  osd_ = new GlassLabel(this);
  osd_->hide();
  nextBar_ = new NextEpisodeBar(this);

  fullscreenTransition_ = new FullscreenTransition(this, [this](const QSize& size) {
    contentSize_ = size;
    layoutOverlays();
    glass_->flush();
  });
  glass_ = new GlassTracker(dynamic_cast<IVideoSurface*>(video_), video_, this);
  glass_->setEnabled(!stage_->hidesVideo());
  connect(stage_, &StageView::changed, this,
          [this] { glass_->setEnabled(stage_->isHidden() || !stage_->hidesVideo()); });
  glass_->track(controls_);
  glass_->track(titleBar_);
  glass_->track(osd_);
  seekHint_ = new SeekHint(controls_);
  glass_->track(seekHint_);
  connect(seekHint_, &SeekHint::pictureWanted, engine_, &PlayerEngine::requestThumbnail);
  connect(engine_, &PlayerEngine::thumbnailReady, seekHint_, &SeekHint::addPicture);
  glass_->track(nextBar_);

  buildMenus();
  controls_->setMenus(audioMenu_, subtitleMenu_, speedMenu_);
  for (QWidget* bar : {static_cast<QWidget*>(controls_), static_cast<QWidget*>(titleBar_)}) {
    bar->installEventFilter(this);
    for (QWidget* part : bar->findChildren<QWidget*>()) part->installEventFilter(this);
  }

  hideTimer_.setSingleShot(true);
  hideTimer_.setInterval(kControlsHideMs);
  connect(&hideTimer_, &QTimer::timeout, this, &MainWindow::maybeHideControls);
  seekRepeatTimer_.setSingleShot(true);
  seekRepeatTimer_.setTimerType(Qt::PreciseTimer);
  connect(&seekRepeatTimer_, &QTimer::timeout, this, &MainWindow::repeatSeek);
  osdTimer_.setSingleShot(true);
  osdTimer_.setInterval(kOsdMs);
  connect(&osdTimer_, &QTimer::timeout, osd_, &GlassLabel::hide);
  loadingTimer_.setSingleShot(true);
  loadingTimer_.setInterval(kLoadingIndicatorDelayMs);
  connect(&loadingTimer_, &QTimer::timeout, this, [this] {
    if (!engine_->state().loaded && lastError_.isEmpty()) stage_->showBusy(tr("Loading…"), false);
  });

  sleepTimer_.setSingleShot(true);
  connect(&sleepTimer_, &QTimer::timeout, this, &MainWindow::fallAsleep);

  connect(controls_, &ControlsBar::playPauseClicked, this, [this] { controller_.togglePause(); });
  connect(controls_, &ControlsBar::seekRequested, this, [this](double s, bool exact) {
    stopNextEpisode();
    if (exact) {
      controller_.seekTo(s);
    } else if (engine_->state().loaded) {
      engine_->seekAbsolute(s, false);
    }
  });
  connect(controls_, &ControlsBar::volumeRequested, this,
          [this](double v) { engine_->setVolume(core::clampVolume(v)); });
  connect(controls_, &ControlsBar::muteClicked, this, [this] { controller_.toggleMute(); });
  connect(controls_, &ControlsBar::fullscreenClicked, this,
          [this] { controller_.toggleFullscreen(); });
  connect(controls_, &ControlsBar::settingsClicked, this, &MainWindow::openSettings);
  connect(titleBar_, &TitleBar::minimizeClicked, this, &MainWindow::minimize);
  connect(nextBar_, &NextEpisodeBar::playRequested, this, [this] {
    if (!controls_->isSeeking()) openLocation(nextEpisodePath_);  // about to seek back
  });
  connect(titleBar_, &TitleBar::closeClicked, this, &MainWindow::close);
  connect(unfinished_, &UnfinishedVideos::changed, this, [this] {
    startReady_ = true;
    continueList_->setVideos(unfinished_->videos());
    layoutStartScreen();
  });
  connect(openButton_, &OpenButton::clicked, this, &MainWindow::requestOpenFile);
  connect(continueList_, &ContinueList::openRequested, this, [this](const QString& path) {
    listClicked_.start();
    openLocation(path);
  });
  connect(continueList_, &ContinueList::forgetRequested, this, [this](const std::string& key) {
    listClicked_.start();
    unfinished_->remove(key);
    background::saves().start([resume = resume_, key] { resume->forget(key); });
  });
  controls_->setVolume(engine_->state().volume);  // e.g. the remembered volume

  if (!settings_.audioLanguage.isEmpty()) {
    engine_->setAudioLanguage(settings_.audioLanguage.toStdString());
  }
  controller_.setSecondSubtitleLanguage(settings_.secondSubtitleLanguage.toStdString());
  if (settings_.nightMode) engine_->setNightMode(true);

  connectEngine();
  if (services.wakeLock) new PlaybackAwake(engine_, services.wakeLock, services.wakeReleaseMs, this);
  connectMediaControls();
  connectUpdater();
  if (instance_) {
    connect(instance_, &InstanceServer::openRequested, this, [this](const OpenRequest& r) {
      openFromAnotherLaunch(r.locations, r.activationToken);
    });
  }
  resize(960, 540);
  // Once the event loop runs: by then a video given at startup is on its way, and nothing is read.
  QTimer::singleShot(0, this, [this] {
    offerUnfinished();
    lookForAppEntry();
  });
}

MainWindow::~MainWindow() {
  // Quitting without a close event (logout, QApplication::quit) still saves the session.
  if (!sessionSaved_) saveSession();
  {
    // Lookups are not waited for: one may be stuck on a drive that is offline.
    QMutexLocker lock(&mailbox_->mutex);
    mailbox_->window = nullptr;
  }
  background::saves().waitForDone();
  // ~QWidget would do this too, but then the children tell a window that is already half gone.
  hide();
}

void MainWindow::connectEngine() {
  connect(engine_, &PlayerEngine::positionChanged, controls_, &ControlsBar::setPosition);
  connect(engine_, &PlayerEngine::positionChanged, this, [this](double seconds) {
    if (seconds > 0 && load_ == Load::Loaded) positionKnown_ = true;  // else the video before's
    if (!osdFollowsPosition_ || !osd_->isVisible()) return;
    setOsdText(QString::fromStdString(core::formatPosition(seconds, engine_->state().duration)));
  });
  connect(engine_, &PlayerEngine::durationChanged, controls_, &ControlsBar::setDuration);
  connect(engine_, &PlayerEngine::volumeChanged, controls_, &ControlsBar::setVolume);
  connect(engine_, &PlayerEngine::mutedChanged, controls_, &ControlsBar::setMuted);
  connect(engine_, &PlayerEngine::speedChanged, controls_, &ControlsBar::setSpeed);
  connect(engine_, &PlayerEngine::pausedChanged, this, [this](bool paused) {
    controls_->setPaused(paused);
    pausedSince_.start();
    if (paused) {
      hideTimer_.stop();
      showControls();
      onMaybeEnded();
    } else {
      stopNextEpisode();  // replayed
      hideTimer_.start();
    }
  });
  connect(engine_, &PlayerEngine::eofReachedChanged, this, [this](bool ended) {
    stopNextEpisode();
    if (ended) onMaybeEnded();
  });
  connect(engine_, &PlayerEngine::tracksChanged, this, [this] {
    controller_.onTracksChanged();
    updateSeekPreview();
  });
  connect(engine_, &PlayerEngine::subtitleLineChanged, this,
          [this] { controller_.onSubtitleLineChanged(); });
  connect(engine_, &PlayerEngine::subtitleLineMissing, this,
          [this](bool forward) { controller_.onSubtitleLineMissing(forward); });
  connect(engine_, &PlayerEngine::audioDevicesListed, this,
          [this](const std::vector<core::AudioDevice>& all, const std::string& system) {
            audioDevices_ = core::devicesToOffer(all, system, engine_->state().audioDevice);
            if (audioDeviceMenu_->isVisible()) rebuildAudioDeviceMenu();
          });
  connect(engine_, &PlayerEngine::chaptersChanged, this, &MainWindow::onChaptersChanged);
  connect(engine_, &PlayerEngine::loopChanged, this, [this](double start, double end) {
    controls_->seekSlider()->setLoop(start, end);
    if (start >= 0) stopNextEpisode();  // set at the end of the video: stay with it
  });
  connect(engine_, &PlayerEngine::playbackRestarted, this, [this] { controller_.onSeekFinished(); });
  connect(engine_, &PlayerEngine::fileStarted, this, [this] { controller_.onFileChanged(); });
  connect(engine_, &PlayerEngine::fileLoaded, this, &MainWindow::onFileLoaded);
  connect(engine_, &PlayerEngine::fileFailed, this, [this](const QString& message) {
    if (load_ != Load::Probing) onFileFailed(message);  // else it was the video before
  });
  connect(engine_, &PlayerEngine::mediaTitleChanged, this, &MainWindow::updateTitle);
  connect(engine_, &PlayerEngine::bufferingChanged, this, [this](bool buffering) {
    if (buffering) {
      stage_->showBusy(tr("Buffering…"), engine_->state().loaded);
    } else if (lastError_.isEmpty() && engine_->state().loaded) {
      stage_->hide();
    }
  });
  connect(engine_, &PlayerEngine::videoAspectChanged, this, [this] {
    fitMiniPlayer();
    seekHint_->setPictureAspect(engine_->videoAspect());
  });
  connect(engine_, &PlayerEngine::screenshotFinished, this, &MainWindow::onScreenshotFinished);
  connect(engine_, &PlayerEngine::clipProgress, this, [this](double share) {
    clipShare_ = share;
    if (osdFollowsClip_ && osd_->isVisible()) showClipProgress();
  });
  connect(engine_, &PlayerEngine::clipFinished, this, &MainWindow::onClipFinished);
  connect(engine_, &PlayerEngine::warningRaised, this,
          [this](const QString& text) { showMessage(text.toStdString()); });
}

void MainWindow::connectMediaControls() {
  if (!mediaControls_) return;
  mediaSession_ = new MediaSession(engine_, mediaControls_, this);
  connect(mediaControls_, &MediaControls::triggered, this, &MainWindow::triggerFromDesktop);
  connect(mediaControls_, &MediaControls::seekByRequested, this, [this](double seconds) {
    stopNextEpisode();
    controller_.seekBy(seconds);
  });
  connect(mediaControls_, &MediaControls::seekToRequested, this, [this](double seconds) {
    stopNextEpisode();
    controller_.seekTo(seconds);
  });
  connect(mediaControls_, &MediaControls::volumeRequested, this,
          [this](double v) { engine_->setVolume(core::clampVolume(v)); });
  connect(mediaControls_, &MediaControls::speedRequested, this,
          [this](double v) { engine_->setSpeed(v); });
  connect(mediaControls_, &MediaControls::openRequested, this, &MainWindow::openLocation);
  connect(mediaControls_, &MediaControls::raiseRequested, this,
          [this] { openFromAnotherLaunch({}, {}); });
}

void MainWindow::updateMediaSession(const QString& title) {
  if (!mediaSession_) return;
  core::OpenVideo video;
  video.id = generation_;
  video.title = titleToShare(title, currentLocation_, currentIsFile_).toStdString();
  video.opening = load_ == Load::Probing || load_ == Load::Opening;
  video.hasNeighbours = hasNeighbours();
  mediaSession_->setVideo(video);
}

void MainWindow::triggerFromDesktop(core::Action action) {
  using core::Action;
  if ((action == Action::NextFile || action == Action::PreviousFile) && !hasNeighbours()) return;
  if (action == Action::Pause || action == Action::Stop) stopNextEpisode();
  controller_.trigger(action);
  if (action == Action::Quit) QApplication::quit();  // also with a dialog open
}

void MainWindow::connectUpdater() {
  if (!updater_ || !updater_->enabled()) return;
  createUpdateBar();

  auto markChecked = [this] {
    settings_.lastUpdateCheck = QDateTime::currentSecsSinceEpoch();
    persistSettings();
  };
  connect(updater_, &Updater::updateAvailable, this, [this, markChecked](const QString& version, bool) {
    markChecked();
    updateBar_->showAvailable(version, updater_->canInstallInApp());
    sayWhatUpdateBarHides();
  });
  connect(updater_, &Updater::upToDate, this, [this, markChecked](bool userInitiated) {
    markChecked();
    if (userInitiated) {
      showMessage(tr("Chobi %1 is up to date").arg(updater_->currentVersion()).toStdString());
    }
  });
  connect(updater_, &Updater::checkFailed, this, [this](const QString& message, bool userInitiated) {
    if (userInitiated) showMessage(tr("Could not check for updates: %1").arg(message).toStdString());
  });
  connect(updater_, &Updater::downloadProgress, updateBar_, &UpdateBar::showProgress);
  connect(updater_, &Updater::installed, this, [this](const QString& version, const QString& path) {
    restartPath_ = path;
    updateBar_->showInstalled(version);
    sayWhatUpdateBarHides();
  });
  connect(updater_, &Updater::installerStarted, this, &MainWindow::quitForInstaller);
  connect(updater_, &Updater::installFailed, this, [this](const QString& message) {
    updateBar_->showError(message);
    sayWhatUpdateBarHides();
  });

  connect(updateBar_, &UpdateBar::installClicked, updater_, &Updater::install);
  connect(updateBar_, &UpdateBar::cancelClicked, updater_, &Updater::cancel);
  connect(updateBar_, &UpdateBar::notesClicked, this,
          [this] { QDesktopServices::openUrl(updater_->notesUrl()); });
  connect(updateBar_, &UpdateBar::restartClicked, this,
          [this] { restartIntoUpdate(restartPath_); });

  // At most one automatic check a day, long after startup so it never competes with playback.
  if (settings_.checkForUpdates &&
      QDateTime::currentSecsSinceEpoch() - settings_.lastUpdateCheck >= kAutoUpdateCheckInterval) {
    QTimer::singleShot(kAutoUpdateCheckDelayMs, this, [this] { checkForUpdates(false); });
  }
}

void MainWindow::createUpdateBar() {
  if (updateBar_) return;
  updateBar_ = new UpdateBar(this);
  glass_->track(updateBar_);
  connect(updateBar_, &UpdateBar::layoutChanged, this, &MainWindow::layoutOverlays);
}

// An AppImage isn't among the desktop's apps by itself. Offers that once, while nothing plays.
void MainWindow::lookForAppEntry() {
  if (!appEntry_) return;
  lookUp([this, entry = appEntry_] {
    entry->followAppImage();
    const bool possible = entry->isPossible(), exists = entry->exists();
    return [this, possible, exists] {
      appEntryExists_ = exists;
      if (!possible) appEntry_.reset();
      const bool busy = load_ != Load::None || mini_ || (updateBar_ && !updateBar_->isHidden());
      if (!possible || exists || settings_.appEntryOffered || busy) return;
      createUpdateBar();
      connect(updateBar_, &UpdateBar::appEntryAnswered, this, [this](bool wanted) {
        settings_.appEntryOffered = true;
        persistSettings();
        if (wanted) setAppEntry(true);
      });
      updateBar_->offerAppEntry();
    };
  });
}

void MainWindow::setAppEntry(bool wanted) {
  lookUp([this, entry = appEntry_, wanted] {
    if (!wanted) entry->remove();
    const bool done = wanted ? entry->add() : !entry->exists();
    return [this, wanted, done] {
      if (done) appEntryExists_ = wanted;
      showMessage((!done    ? tr("Could not change the app menu")
                   : wanted ? tr("Chobi is in the app menu now")
                            : tr("Chobi is no longer in the app menu"))
                      .toStdString());
    };
  });
}

// The mini player has no room for the bar.
void MainWindow::sayWhatUpdateBarHides() {
  if (mini_) showMessage(updateBar_->text().toStdString());
}

void MainWindow::checkForUpdates(bool userInitiated) {
  if (!updater_ || !updater_->enabled()) return;
  if (userInitiated) showMessage(tr("Checking for updates…").toStdString());
  updater_->check(userInitiated);
}

void MainWindow::restartIntoUpdate(const QString& executable) {
  if (executable.isEmpty()) return;
  saveSession();  // the new process resumes the current video from this position
  background::saves().waitForDone();
  sessionSaved_ = true;
  QStringList args;
  if (!currentLocation_.isEmpty()) args << QStringLiteral("--") << currentLocation_;
  if (instance_) instance_->close();  // the new process must not hand its video back to us
  if (QProcess::startDetached(executable, args)) {
    close();
  } else if (instance_) {
    instance_->listen();
  }
}

void MainWindow::quitForInstaller() {
  saveSession();
  background::saves().waitForDone();
  sessionSaved_ = true;
  close();
  QApplication::quit();
}

QString MainWindow::updateBarText() const {
  return updateBar_ && updateBar_->isVisible() ? updateBar_->text() : QString();
}

void MainWindow::buildMenus() {
  audioMenu_ = new GlassMenu(tr("Audio"), this);
  subtitleMenu_ = new GlassMenu(tr("Subtitles"), this);
  secondSubtitleMenu_ = new GlassMenu(tr("Second subtitle"), this);
  subtitleStyleMenu_ = new GlassMenu(tr("Style"), this);
  audioDeviceMenu_ = new GlassMenu(tr("Audio device"), this);
  sleepMenu_ = new GlassMenu(tr("Sleep timer"), this);
  speedMenu_ = new GlassMenu(tr("Speed"), this);
  chapterMenu_ = new GlassMenu(tr("Chapters"), this);
  pictureMenu_ = new GlassMenu(tr("Picture"), this);
  connect(audioMenu_, &QMenu::aboutToShow, this, [this] {
    engine_->requestAudioDevices();  // now: headphones come and go
    rebuildAudioMenu();
  });
  connect(audioDeviceMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildAudioDeviceMenu);
  connect(subtitleStyleMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildSubtitleStyleMenu);
  connect(sleepMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildSleepMenu);
  connect(subtitleMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildSubtitleMenu);
  connect(secondSubtitleMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildSecondSubtitleMenu);
  connect(speedMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildSpeedMenu);
  connect(chapterMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildChapterMenu);
  connect(pictureMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildPictureMenu);
  for (GlassMenu* m : {audioMenu_, audioDeviceMenu_, subtitleMenu_, secondSubtitleMenu_,
                       subtitleStyleMenu_, speedMenu_, chapterMenu_, pictureMenu_, sleepMenu_}) {
    glass_->track(m, GlassMenu::kRadius);
    connect(m, &QMenu::aboutToHide, this, [this] { hideTimer_.start(); });
  }
}

void MainWindow::rebuildAudioMenu() {
  QActionGroup* group = startOver(audioMenu_);
  int index = 0;
  for (const core::Track& t : engine_->tracks()) {
    if (t.type != core::TrackType::Audio) continue;
    const QString text = QStringLiteral("%1. %2").arg(++index).arg(menuText(core::trackLabel(t)));
    QAction* a = addChoice(audioMenu_, group, text, t.selected);
    const std::int64_t id = t.id;
    connect(a, &QAction::triggered, this, [this, id] { controller_.chooseAudioTrack(id); });
  }
  if (index == 0) audioMenu_->addAction(tr("No audio tracks"))->setEnabled(false);
  audioMenu_->addSeparator();
  addSoundControls(index > 0);
}

void MainWindow::addSoundControls(bool hasAudio) {
  QString device;
  for (const core::AudioDevice& d : audioDevices_) {
    if (!d.id.empty() && d.id == engine_->state().audioDevice) device = menuText(d.name);
  }
  const QFontMetrics metrics(audioMenu_->font());
  const QString title = tr("Audio device");
  audioDeviceMenu_->setTitle(
      device.isEmpty() ? title
                       : title + QLatin1Char('\t') +
                             metrics.elidedText(device, Qt::ElideRight, kMaxDeviceTextWidth));
  audioDeviceMenu_->setIcon(glyphIcon(Glyph::Volume, theme::kAccentText, theme::kOnAccent));
  audioMenu_->addMenu(audioDeviceMenu_);

  const auto boostText = [](double decibels) {
    return decibels > 0 ? tr("+%1 dB").arg(std::lround(decibels)) : tr("Off");
  };
  const auto addRow = [this](MenuStepper* stepper) {
    auto* row = new QWidgetAction(audioMenu_);
    row->setDefaultWidget(stepper);
    audioMenu_->addAction(row);
    return row;
  };
  const QString widest = delayText(-core::kMaxAudioDelay, 2);  // the rows line up
  auto* delay = new MenuStepper(tr("Audio delay"), tr("Earlier (J)"), tr("Later (K)"), widest);
  const auto showDelay = [delay](double s) { delay->setValue(delayText(s, 2), s == 0); };
  showDelay(engine_->state().audioDelay);
  connect(engine_, &PlayerEngine::audioDelayChanged, delay, showDelay);
  connect(delay, &MenuStepper::stepped, this, [this](int direction) {
    controller_.changeAudioDelay(direction * core::kAudioDelayStep);
  });
  connect(delay, &MenuStepper::resetRequested, this, [this] { controller_.resetAudioDelay(); });
  addRow(delay)->setEnabled(hasAudio);

  auto* boost = new MenuStepper(tr("Volume boost"), tr("Less"), tr("More"), widest);
  const auto showBoost = [boost, boostText](double dB) { boost->setValue(boostText(dB), dB == 0); };
  showBoost(engine_->state().volumeBoost);
  connect(engine_, &PlayerEngine::volumeBoostChanged, boost, showBoost);
  connect(boost, &MenuStepper::stepped, this, [this](int direction) {
    controller_.changeVolumeBoost(direction * core::kVolumeBoostStep);
  });
  connect(boost, &MenuStepper::resetRequested, this, [this] { controller_.resetVolumeBoost(); });
  addRow(boost);

  QAction* night = audioMenu_->addAction(tr("Night mode\tD"));
  night->setCheckable(true);
  night->setChecked(engine_->state().nightMode);
  connect(night, &QAction::triggered, this, [this] { controller_.toggleNightMode(); });
}

void MainWindow::rebuildAudioDeviceMenu() {
  QActionGroup* group = startOver(audioDeviceMenu_);
  const std::string chosen = engine_->state().audioDevice;
  connect(addChoice(audioDeviceMenu_, group, tr("As in the system"), chosen.empty()),
          &QAction::triggered, this, [this] { chooseAudioDevice({}); });
  for (const core::AudioDevice& d : audioDevices_) {
    if (d.id.empty()) continue;
    QAction* a = addChoice(audioDeviceMenu_, group, menuText(d.name), d.id == chosen);
    connect(a, &QAction::triggered, this, [this, id = d.id] { chooseAudioDevice(id); });
  }
}

// Kept also when the device is gone the next time: it may only be unplugged for now.
void MainWindow::chooseAudioDevice(const std::string& id) {
  engine_->setAudioDevice(id);
  settings_.audioDevice = QString::fromStdString(id);
  if (!settingsStore_) return;
  background::saves().start(
      [store = settingsStore_, value = settings_.audioDevice] { store->saveAudioDevice(value); });
}

void MainWindow::rebuildSubtitleMenu() {
  QActionGroup* group = startOver(subtitleMenu_);
  const bool visible = engine_->state().subtitlesVisible;
  struct Item {
    QString text;
    std::int64_t id;
    bool selected;
  };
  std::vector<Item> items;
  bool anySelected = false;
  int texts = 0;
  QString second;
  for (const core::Track& t : engine_->tracks()) {
    if (t.type != core::TrackType::Subtitle) continue;
    anySelected = anySelected || t.selected;
    if (!core::isPictureSubtitle(t)) ++texts;
    if (t.secondary) second = languageOf(t);
    items.push_back(
        {QStringLiteral("%1. %2").arg(items.size() + 1).arg(menuText(core::trackLabel(t))), t.id,
         t.selected});
  }

  QAction* off = addChoice(subtitleMenu_, group, tr("Off\tS"), !anySelected || !visible);
  connect(off, &QAction::triggered, this, [this] { controller_.chooseSubtitle(0); });

  for (const Item& item : items) {
    QAction* a = addChoice(subtitleMenu_, group, item.text, item.selected && visible);
    const std::int64_t id = item.id;
    connect(a, &QAction::triggered, this, [this, id] { controller_.chooseSubtitle(id); });
  }
  subtitleMenu_->addSeparator();
  if (texts > 1) {
    const QString title = tr("Second subtitle");
    secondSubtitleMenu_->setTitle(second.isEmpty() ? title : title + QLatin1Char('\t') + second);
    secondSubtitleMenu_->setIcon(glyphIcon(Glyph::Subtitles, theme::kAccentText, theme::kOnAccent));
    subtitleMenu_->addMenu(secondSubtitleMenu_)->setEnabled(anySelected && visible);
  }
  const core::SubtitleLook& look = engine_->state().subtitleLook;
  subtitleStyleMenu_->setTitle(look.color == 0 ? tr("Style")
                                               : tr("Style") + QLatin1Char('\t') +
                                                     QString::fromStdString(core::tr(
                                                         core::kSubtitleColors[look.color].name)));
  subtitleStyleMenu_->setIcon(glyphIcon(Glyph::Picture, theme::kAccentText, theme::kOnAccent));
  subtitleMenu_->addMenu(subtitleStyleMenu_);
  addSubtitleSteppers(!items.empty());
  subtitleMenu_->addSeparator();
  QAction* load = subtitleMenu_->addAction(glyphIcon(Glyph::AddSubtitle, theme::kDimText),
                                           tr("Load subtitle file…"));
  load->setEnabled(engine_->state().loaded);
  connect(load, &QAction::triggered, this, &MainWindow::openSubtitleDialog);
}

void MainWindow::rebuildSecondSubtitleMenu() {
  QActionGroup* group = startOver(secondSubtitleMenu_);
  std::vector<const core::Track*> choices;
  bool any = false;
  for (const core::Track& t : engine_->tracks()) {
    if (t.type != core::TrackType::Subtitle || t.selected || core::isPictureSubtitle(t)) continue;
    choices.push_back(&t);
    any = any || t.secondary;
  }
  connect(addChoice(secondSubtitleMenu_, group, tr("Off"), !any), &QAction::triggered, this,
          [this] { controller_.chooseSecondSubtitle(0); });
  for (const core::Track* t : choices) {
    QAction* a =
        addChoice(secondSubtitleMenu_, group, menuText(core::trackLabel(*t)), t->secondary);
    connect(a, &QAction::triggered, this,
            [this, id = t->id] { controller_.chooseSecondSubtitle(id); });
  }
}

void MainWindow::rebuildSubtitleStyleMenu() {
  QActionGroup* colors = startOver(subtitleStyleMenu_);
  const core::SubtitleLook look = engine_->state().subtitleLook;
  for (std::size_t i = 0; i < std::size(core::kSubtitleColors); ++i) {
    QAction* a =
        addChoice(subtitleStyleMenu_, colors,
                  QString::fromStdString(core::tr(core::kSubtitleColors[i].name)), i == look.color);
    connect(a, &QAction::triggered, this, [this, i] { controller_.setSubtitleColor(i); });
  }
  subtitleStyleMenu_->addSeparator();
  auto* backgrounds = new QActionGroup(colors);  // goes along with it
  for (std::size_t i = 0; i < std::size(core::kSubtitleBackgrounds); ++i) {
    QAction* a = addChoice(subtitleStyleMenu_, backgrounds,
                           QString::fromStdString(core::tr(core::kSubtitleBackgrounds[i].name)),
                           i == look.background);
    connect(a, &QAction::triggered, this, [this, i] { controller_.setSubtitleBackground(i); });
  }
  subtitleStyleMenu_->addSeparator();
  auto* height = new MenuStepper(tr("Height"), tr("Lower"), tr("Higher"), tr("Normal"));
  const auto showHeight = [this, height] {
    const int lift = engine_->state().subtitleLook.lift;
    height->setValue(lift == 0 ? tr("Normal") : QStringLiteral("+%1%").arg(lift), lift == 0);
  };
  showHeight();
  connect(engine_, &PlayerEngine::subtitleLookChanged, height, showHeight);
  connect(height, &MenuStepper::stepped, this, [this](int direction) {
    controller_.changeSubtitleLift(direction * core::kSubtitleLiftStep);
  });
  connect(height, &MenuStepper::resetRequested, this, [this] { controller_.resetSubtitleLift(); });
  auto* row = new QWidgetAction(subtitleStyleMenu_);
  row->setDefaultWidget(height);
  subtitleStyleMenu_->addAction(row);
}

void MainWindow::addSubtitleSteppers(bool enabled) {
  const auto addRow = [this, enabled](MenuStepper* row) {
    auto* action = new QWidgetAction(subtitleMenu_);
    action->setDefaultWidget(row);
    action->setEnabled(enabled);
    subtitleMenu_->addAction(action);
  };
  const QString widest = delayText(-core::kMaxSubtitleDelay, 1);  // both rows line up
  auto* delay = new MenuStepper(tr("Delay"), tr("Earlier (Z)"), tr("Later (X)"), widest);
  const auto showDelay = [delay](double s) { delay->setValue(delayText(s, 1), s == 0); };
  showDelay(engine_->state().subtitleDelay);
  connect(engine_, &PlayerEngine::subtitleDelayChanged, delay, showDelay);
  connect(delay, &MenuStepper::stepped, this, [this](int direction) {
    controller_.changeSubtitleDelay(direction * core::kSubtitleDelayStep);
  });
  connect(delay, &MenuStepper::resetRequested, this, [this] { controller_.resetSubtitleDelay(); });
  addRow(delay);

  auto* size = new MenuStepper(tr("Size"), tr("Smaller (−)"), tr("Bigger (+)"), widest);
  const auto showSize = [size](double scale) {
    size->setValue(QString::number(std::lround(scale * 100)) + QLatin1Char('%'), scale == 1);
  };
  showSize(engine_->state().subtitleScale);
  connect(engine_, &PlayerEngine::subtitleScaleChanged, size, showSize);
  connect(size, &MenuStepper::stepped, this, [this](int direction) {
    controller_.changeSubtitleScale(direction * core::kSubtitleScaleStep);
  });
  connect(size, &MenuStepper::resetRequested, this, [this] { controller_.resetSubtitleScale(); });
  addRow(size);
}

void MainWindow::rebuildSpeedMenu() {
  QActionGroup* group = startOver(speedMenu_);
  const double now = engine_->state().speed;
  for (double speed : core::kPlaybackSpeeds) {
    const bool current = qFuzzyCompare(speed, now);
    // Each key stands at the speed it leads to from here.
    QStringList keys;
    if (!current && speed == core::slowerSpeed(now)) keys << QStringLiteral("[");
    if (!current && speed == core::fasterSpeed(now)) keys << QStringLiteral("]");
    if (speed == 1) keys << QStringLiteral("\\");
    QString text = speedText(speed);
    if (!keys.isEmpty()) text += QLatin1Char('\t') + keys.join(QStringLiteral("  "));
    QAction* a = addChoice(speedMenu_, group, text, current);
    connect(a, &QAction::triggered, this, [this, speed] { engine_->setSpeed(speed); });
  }
  speedMenu_->addSeparator();
  const bool video = engine_->state().loaded && core::showsVideo(engine_->tracks());
  for (const auto& [text, forward] :
       {std::pair{tr("Next frame\t."), true}, std::pair{tr("Previous frame\t,"), false}}) {
    QAction* a = speedMenu_->addAction(text);
    a->setEnabled(video);
    connect(a, &QAction::triggered, this, [this, forward = forward] {
      if (!forward) stopNextEpisode();
      controller_.stepFrame(forward);
    });
  }
}

void MainWindow::rebuildChapterMenu() {
  QActionGroup* group = startOver(chapterMenu_);
  const std::vector<core::Chapter>& chapters = engine_->chapters();
  const core::PlaybackState& state = engine_->state();
  const std::optional<std::size_t> current = core::chapterAt(chapters, state.position);
  const QFontMetrics metrics(chapterMenu_->font());
  QPointer<QAction> currentAction;
  for (std::size_t i = 0; i < chapters.size(); ++i) {
    std::string name = core::chapterName(chapters, i);
    const std::string number = std::to_string(i + 1);
    // The number once is enough.
    if (name != core::tr("Chapter %1", {number})) name = number + ". " + name;
    const QString text =
        metrics.elidedText(QString::fromStdString(name), Qt::ElideRight, kMaxChapterTextWidth);
    const QString time =
        QString::fromStdString(core::formatTime(chapters[i].start, state.duration >= 3600));
    QAction* a = addChoice(chapterMenu_, group,
                           menuText(text.toStdString()) + QLatin1Char('\t') + time, i == current);
    if (i == current) currentAction = a;
    connect(a, &QAction::triggered, this, [this, i] {
      stopNextEpisode();
      controller_.goToChapter(i);
    });
  }
  // Once the menu is open: a long one scrolls to where playback is.
  QTimer::singleShot(0, chapterMenu_, [this, currentAction] {
    if (currentAction && chapterMenu_->isVisible()) chapterMenu_->setActiveAction(currentAction);
  });
}

void MainWindow::onChaptersChanged() {
  controls_->seekSlider()->setChapters(engine_->chapters());
  // An open menu may be about the previous video by now.
  if (chapterMenu_->isVisible()) chapterMenu_->close();
  chapterMenu_->menuAction()->setVisible(!engine_->chapters().empty());
}

void MainWindow::rebuildPictureMenu() {
  QActionGroup* group = startOver(pictureMenu_);
  const core::PlaybackState& state = engine_->state();
  QAction* fill = pictureMenu_->addAction(tr("Fill screen\tW"));
  fill->setCheckable(true);
  fill->setChecked(state.fillScreen);
  connect(fill, &QAction::triggered, this, [this] { controller_.toggleFillScreen(); });
  pictureMenu_->addSeparator();

  for (const core::AspectRatio& ratio : core::kAspectRatios) {
    const QString text =
        ratio.value > 0 ? QString::fromLatin1(ratio.name) : tr("Aspect ratio as in the file");
    QAction* a = addChoice(pictureMenu_, group, text, ratio.value == state.aspectRatio);
    connect(a, &QAction::triggered, this,
            [this, value = ratio.value] { controller_.setAspectRatio(value); });
  }
  pictureMenu_->addSeparator();

  const auto addRow = [this](MenuStepper* stepper) {
    auto* row = new QWidgetAction(pictureMenu_);
    row->setDefaultWidget(stepper);
    pictureMenu_->addAction(row);
  };
  auto* zoom = new MenuStepper(tr("Zoom"), tr("Smaller"), tr("Bigger"), QStringLiteral("100%"));
  const auto showZoom = [zoom](double value) {
    zoom->setValue(QString::number(std::lround(value * 100)) + QLatin1Char('%'), value == 1);
  };
  showZoom(state.zoom);
  connect(engine_, &PlayerEngine::zoomChanged, zoom, showZoom);
  connect(zoom, &MenuStepper::stepped, this,
          [this](int direction) { controller_.changeZoom(direction * core::kZoomStep); });
  connect(zoom, &MenuStepper::resetRequested, this, [this] { controller_.resetZoom(); });
  addRow(zoom);

  auto* rotation =
      new MenuStepper(tr("Rotate"), tr("To the left"), tr("To the right"), QStringLiteral("100%"));
  const auto showRotation = [rotation](int degrees) {
    rotation->setValue(QString::number(degrees) + QChar(0xB0), degrees == 0);
  };
  showRotation(state.rotation);
  connect(engine_, &PlayerEngine::rotationChanged, rotation, showRotation);
  connect(rotation, &MenuStepper::stepped, this,
          [this](int direction) { controller_.rotate(direction > 0); });
  connect(rotation, &MenuStepper::resetRequested, this, [this] { controller_.resetRotation(); });
  addRow(rotation);

  auto* brightness =
      new MenuStepper(tr("Brightness"), tr("Darker"), tr("Brighter"), QStringLiteral("100%"));
  const auto showBrightness = [brightness](int level) {
    brightness->setValue(signedText(level), level == 0);
  };
  showBrightness(state.brightness);
  connect(engine_, &PlayerEngine::brightnessChanged, brightness, showBrightness);
  connect(brightness, &MenuStepper::stepped, this, [this](int direction) {
    controller_.changeBrightness(direction * core::kPictureLevelStep);
  });
  connect(brightness, &MenuStepper::resetRequested, this,
          [this] { controller_.resetBrightness(); });
  addRow(brightness);

  auto* contrast = new MenuStepper(tr("Contrast"), tr("Less"), tr("More"), QStringLiteral("100%"));
  const auto showContrast = [contrast](int level) {
    contrast->setValue(signedText(level), level == 0);
  };
  showContrast(state.contrast);
  connect(engine_, &PlayerEngine::contrastChanged, contrast, showContrast);
  connect(contrast, &MenuStepper::stepped, this, [this](int direction) {
    controller_.changeContrast(direction * core::kPictureLevelStep);
  });
  connect(contrast, &MenuStepper::resetRequested, this, [this] { controller_.resetContrast(); });
  addRow(contrast);

  QAction* deinterlace = pictureMenu_->addAction(tr("Deinterlace"));
  deinterlace->setCheckable(true);
  deinterlace->setChecked(state.deinterlace);
  connect(deinterlace, &QAction::triggered, this, [this] { controller_.toggleDeinterlace(); });
}

void MainWindow::rebuildSleepMenu() {
  QActionGroup* group = startOver(sleepMenu_);
  const int left = sleep_ == Sleep::Minutes ? sleepMinutesLeft() : 0;
  if (left > 0) {
    sleepMenu_->addAction(tr("Pauses in %1 min").arg(left))->setEnabled(false);
    sleepMenu_->addSeparator();
  }
  connect(addChoice(sleepMenu_, group, tr("Off"), sleep_ == Sleep::Off), &QAction::triggered, this,
          [this] { setSleep(Sleep::Off); });
  for (const int minutes : kSleepMinutes) {
    QAction* a = addChoice(sleepMenu_, group, tr("%1 minutes").arg(minutes),
                           sleep_ == Sleep::Minutes && minutes == sleepMinutes_);
    connect(a, &QAction::triggered, this, [this, minutes] { setSleep(Sleep::Minutes, minutes); });
  }
  connect(addChoice(sleepMenu_, group, tr("At the end of this video"), sleep_ == Sleep::EndOfVideo),
          &QAction::triggered, this, [this] { setSleep(Sleep::EndOfVideo); });
}

int MainWindow::sleepMinutesLeft() const {
  return (sleepTimer_.remainingTime() + sleepMinuteMs_ - 1) / sleepMinuteMs_;
}

void MainWindow::setSleep(Sleep sleep, int minutes) {
  sleep_ = sleep;
  sleepMinutes_ = minutes;
  sleepTimer_.stop();
  pauseWhenLoaded_ = false;
  if (sleep == Sleep::Minutes) sleepTimer_.start(minutes * sleepMinuteMs_);
  showMessage((sleep == Sleep::Off       ? tr("Sleep timer off")
               : sleep == Sleep::Minutes ? tr("Pauses in %1 min").arg(minutes)
                                         : tr("Pauses at the end of this video"))
                  .toStdString());
}

// Nothing goes on by itself from here, and the place is saved: the computer may be next to sleep.
void MainWindow::fallAsleep() {
  sleep_ = Sleep::Off;
  sleepTimer_.stop();
  stopNextEpisode();
  if (load_ == Load::Probing || load_ == Load::Opening) pauseWhenLoaded_ = true;
  controller_.pause();
  saveSession();
  showMessage(tr("Paused by the sleep timer").toStdString());
}

void MainWindow::openLocation(const QString& location) {
  ++gathering_;
  if (!mediaSourceFromArgument(location)) {
    showMessage(tr("Cannot open %1").arg(location).toStdString());
    return;
  }
  queue_.clear();
  skipDirection_ = 0;
  queueChanged();
  openVideo(location);
}

void MainWindow::openLocations(const QStringList& locations) {
  if (locations.isEmpty()) return;
  if (locations.size() == 1) return openLocation(locations.first());
  lookUp([this, gathering = ++gathering_, locations] {
    std::vector<std::string> videos = collectVideos(locations);
    return [this, gathering, first = locations.first(), videos = std::move(videos)] {
      if (gathering != gathering_) return;             // the user already opened something else
      if (videos.empty()) return openLocation(first);  // which tells what is wrong with it
      startQueue(videos);
    };
  });
}

// One video alone is no queue: its folder decides what is next.
void MainWindow::startQueue(std::vector<std::string> videos) {
  if (videos.size() == 1) return openLocation(QString::fromStdString(videos.front()));
  queue_.set(std::move(videos), std::nullopt);
  skipped_ = 0;
  playFromQueue(0, 1);
}

void MainWindow::addToQueue(const QStringList& locations) {
  lookUp([this, gathering = ++gathering_, locations] {
    std::vector<std::string> videos = collectVideos(locations);
    return [this, gathering, videos = std::move(videos)] {
      if (gathering != gathering_) return;
      if (videos.empty()) {
        showMessage(tr("There are no videos in it").toStdString());
        return;
      }
      const bool idle = load_ == Load::None;
      if (queue_.empty() && !idle) queue_.set({currentLocation_.toStdString()}, 0);
      const std::size_t first = queue_.size();
      queue_.append(videos);
      queueChanged();
      if (!idle || first >= queue_.size()) return;
      skipped_ = 0;
      playFromQueue(first, 1);
    };
  });
}

void MainWindow::playFromQueue(std::size_t index, int direction) {
  if (index >= queue_.size()) return;
  const std::string location = queue_.items()[index];
  queue_.setCurrent(index);
  skipDirection_ = direction;
  openVideo(QString::fromStdString(location));
  queueChanged();
}

// One bad file must not end the evening. False: nothing left to try.
bool MainWindow::skipBrokenVideo() {
  if (skipDirection_ == 0 || queue_.empty() || ++skipped_ >= queue_.size()) return false;
  const auto next = queue_.neighbour(skipDirection_, repeat_ == core::Repeat::All);
  if (!next) return false;
  const QString name = displayName_;
  playFromQueue(*next, skipDirection_);
  showMessage(tr("Skipped “%1”: it can't be played").arg(name).toStdString());
  return true;
}

void MainWindow::queueChanged() {
  if (queueDialog_) queueDialog_->setQueue(queue_, repeat_);
  updateMediaSession(shownTitle());
}

void MainWindow::showQueue() { QTimer::singleShot(0, this, &MainWindow::openQueue); }

void MainWindow::openQueue() {
  if (queueDialog_) return;
  stopNextEpisode();
  QueueDialog dialog(this);
  queueDialog_ = &dialog;
  dialog.setQueue(queue_, repeat_);
  connect(&dialog, &QueueDialog::playRequested, this, [this](std::size_t index) {
    skipped_ = 0;
    playFromQueue(index, 0);
  });
  connect(&dialog, &QueueDialog::moveRequested, this, [this](std::size_t from, std::size_t to) {
    queue_.move(from, to);
    queueChanged();
  });
  connect(&dialog, &QueueDialog::removeRequested, this, [this](std::size_t index) {
    queue_.remove(index);
    queueChanged();
  });
  connect(&dialog, &QueueDialog::sortRequested, this, [this] {
    queue_.sort();
    queueChanged();
  });
  connect(&dialog, &QueueDialog::shuffleRequested, this, [this] {
    queue_.shuffle([](std::size_t n) {
      return static_cast<std::size_t>(QRandomGenerator::global()->bounded(static_cast<quint32>(n)));
    });
    queueChanged();
  });
  connect(&dialog, &QueueDialog::clearRequested, this, [this] {
    ++gathering_;
    queue_.clear();
    queueChanged();
  });
  connect(&dialog, &QueueDialog::repeatRequested, this, [this](core::Repeat repeat) {
    repeat_ = repeat;
    queueChanged();
  });
  connect(&dialog, &QueueDialog::addRequested, this, &MainWindow::addToQueue);
  Veil veil(this);
  if (osd_->isVisible()) osd_->raise();
  glass_->track(&dialog, GlassDialog::kRadius);
  dialog.exec();
}

void MainWindow::showShortcuts() {
  QTimer::singleShot(0, this, [this] {
    stopNextEpisode();
    ShortcutsDialog dialog(this);
    Veil veil(this);
    glass_->track(&dialog, GlassDialog::kRadius);
    dialog.exec();
  });
}

void MainWindow::openVideo(const QString& location) {
  const std::optional<MediaSource> source = mediaSourceFromArgument(location);
  if (!source) {
    showMessage(tr("Cannot open %1").arg(location).toStdString());
    return;
  }

  saveResumePosition();
  const quint64 generation = ++generation_;
  currentLocation_ = source->location;
  currentIsFile_ = source->isLocalFile;
  load_ = Load::Probing;
  pendingSteps_ = 0;
  stopNextEpisode();
  displayName_ = source->isLocalFile ? QFileInfo(source->location).fileName() : source->location;
  resumeKey_.clear();
  resumePath_.clear();
  positionKnown_ = false;
  lastError_.clear();
  unfinished_->clear();
  if (updateBar_ && updateBar_->isOffering()) updateBar_->hide();  // asks again another time
  stage_->hide();
  layoutStartScreen();
  loadingTimer_.start();
  updateSeekPreview();
  updateTitle();

  if (!source->isLocalFile) {
    load_ = Load::Opening;
    controller_.setNextChoices({});  // kept for files only, like the position
    engine_->open(source->location.toStdString(), 0, {});
    emit probeFinished();
    return;
  }

  lastDirectory_ = QFileInfo(source->location).absolutePath();
  const QString path = source->location;
  const std::vector<std::string> prefs = preferredLanguages_;
  const std::shared_ptr<ResumeService> resume = settings_.resumePlayback ? resume_ : nullptr;
  lookUp([this, generation, path, prefs, resume] {
    ProbeResult result = probeMedia(path, prefs, resume.get());
    return [this, generation, result = std::move(result)] { onProbeFinished(generation, result); };
  });
}

// Runs `job` on a worker thread and what it returns on this one, unless the window is gone by then.
// The job itself must not touch the window.
void MainWindow::lookUp(std::function<std::function<void()>()> job) {
  lookUp(background::lookups(), std::move(job));
}

void MainWindow::lookUp(QThreadPool& pool, std::function<std::function<void()>()> job) {
  pool.start([mailbox = mailbox_, job = std::move(job)] {
    std::function<void()> deliver = job();
    QMutexLocker lock(&mailbox->mutex);
    if (mailbox->window) {
      QMetaObject::invokeMethod(mailbox->window, std::move(deliver), Qt::QueuedConnection);
    }
  });
}

void MainWindow::onProbeFinished(quint64 generation, const ProbeResult& result) {
  if (generation != generation_) return;  // the user already opened something else
  if (!result.exists) {
    engine_->stop();  // the previous video would keep playing behind the message
    onFileFailed(result.error);
    emit probeFinished();
    return;
  }

  if (result.isFolder) {
    startQueue(result.videos);
    emit probeFinished();
    return;
  }

  resumeKey_ = result.resumeKey;
  resumePath_ = result.path;
  std::vector<core::SubtitleFile> subtitles;
  for (std::size_t i = 0; i < result.subtitles.size(); ++i) {
    const ExternalSubtitle& s = result.subtitles[i];
    // A "Subs" folder often holds dozens of languages. One the user doesn't read is only offered.
    const bool readable = s.info.folder.empty() || s.info.language.empty() ||
                          std::find(preferredLanguages_.begin(), preferredLanguages_.end(),
                                    s.info.language) != preferredLanguages_.end();
    subtitles.push_back(
        {s.path.toStdString(), s.info.title, s.info.languageTag, i == 0 && readable});
  }
  const double start = result.resumePosition.value_or(0.0);
  load_ = Load::Opening;
  controller_.setNextChoices(result.choices);
  engine_->open(result.path.toStdString(), start, std::move(subtitles));
  if (start > 0) showMessage(tr("Resuming at %1").arg(QString::fromStdString(core::formatTime(start))).toStdString());
  emit probeFinished();
}

void MainWindow::requestAdjacentFile(bool next) {
  if (!queue_.empty()) {
    const auto target = queue_.neighbour(next ? 1 : -1, repeat_ == core::Repeat::All);
    skipped_ = 0;
    if (target) {
      playFromQueue(*target, next ? 1 : -1);
    } else {
      showMessage((next ? tr("No next video in the queue") : tr("No previous video in the queue"))
                      .toStdString());
    }
    return;
  }
  if (currentLocation_.isEmpty()) return;
  if (!currentIsFile_) {
    showMessage((next ? tr("No next video") : tr("No previous video")).toStdString());
    return;
  }
  pendingSteps_ += next ? 1 : -1;
  listCurrentFolder();
}

void MainWindow::listCurrentFolder() {
  if (listingGeneration_ == generation_) return;
  listingGeneration_ = generation_;
  lookUp([this, generation = generation_, path = currentLocation_] {
    FolderListing listing = listFolder(path);
    return [this, generation, listing = std::move(listing)] { onFolderListed(generation, listing); };
  });
}

void MainWindow::onFolderListed(quint64 generation, const FolderListing& listing) {
  if (generation != generation_) return;  // the user already opened something else
  listingGeneration_ = 0;
  const int steps = std::exchange(pendingSteps_, 0);
  const bool offer = std::exchange(offerPending_, false);
  const QDir folder = QFileInfo(currentLocation_).absoluteDir();

  if (steps != 0) {
    const int current = static_cast<int>(listing.videos.current);
    const int last = static_cast<int>(listing.videos.names.size()) - 1;
    const int target = std::clamp(current + steps, 0, last);
    if (target != current) {
      openLocation(folder.filePath(
          QString::fromStdString(listing.videos.names[static_cast<std::size_t>(target)])));
    } else {
      showMessage((steps > 0 ? tr("No next video in this folder")
                             : tr("No previous video in this folder")).toStdString());
    }
  } else if (offer && listing.nextEpisode && canOfferNextEpisode()) {
    const QString name = QString::fromStdString(*listing.nextEpisode);
    nextEpisodePath_ = folder.filePath(name);
    osd_->hide();  // in the smallest window they would share one place
    showControls();  // in fullscreen they may be gone by now
    nextBar_->start(QFileInfo(name).completeBaseName());
    layoutNextEpisode();
  }
  emit folderListed();
}

bool MainWindow::hasEnded() const {
  const core::PlaybackState& s = engine_->state();
  return load_ == Load::Loaded && s.eofReached && s.paused && !controls_->isSeeking();
}

// Whether the current video just ended and playing on by itself is what the user expects.
bool MainWindow::canOfferNextEpisode() const {
  const core::PlaybackState& s = engine_->state();
  // An unfinished download ends early; its position is kept, so it isn't done with either.
  const bool complete =
      s.duration <= 0 || s.position >= s.duration * core::ResumeStore::kMaxWatchedRatio;
  return settings_.autoPlayNext && currentIsFile_ && queue_.empty() && hasEnded() && complete &&
         !isMinimized() && !QApplication::activeModalWidget();
}

// At the end mpv reports first that it is reached and a moment later that it paused there. Only
// after both does Space mean replay, so each report comes here and the second one counts.
void MainWindow::onMaybeEnded() {
  if (!hasEnded()) return;
  // Paused long before, and then taken to the end by hand: that isn't a video that ended.
  const bool played = !pausedSince_.isValid() || pausedSince_.elapsed() < kEndPauseMs;
  if (played && (sleep_ == Sleep::EndOfVideo || repeat_ == core::Repeat::One || !queue_.empty())) {
    // Not from inside the engine's report.
    QTimer::singleShot(0, this, [this, generation = generation_] {
      if (generation == generation_ && hasEnded() && !playOn() && canOfferNextEpisode()) {
        offerPending_ = true;
        listCurrentFolder();
      }
    });
    return;
  }
  if (!canOfferNextEpisode()) return;
  offerPending_ = true;
  listCurrentFolder();  // now, so an episode that arrived during playback is found
}

// What the user has set for the end of a video. False: nothing.
bool MainWindow::playOn() {
  if (sleep_ == Sleep::EndOfVideo) {
    fallAsleep();
    return true;
  }
  if (repeat_ == core::Repeat::One) {
    controller_.replay();
    return true;
  }
  if (queue_.empty()) return false;
  const auto next = queue_.neighbour(1, repeat_ == core::Repeat::All);
  if (!next) return true;  // that was the last one
  skipped_ = 0;
  if (next == queue_.current()) {
    controller_.replay();
  } else {
    playFromQueue(*next, 1);
  }
  return true;
}

void MainWindow::stopNextEpisode() {
  offerPending_ = false;
  nextBar_->stop();
}

void MainWindow::layoutNextEpisode() {
  if (nextBar_->isHidden()) return;
  const QSize size = nextBar_->preferredSize(controls_->width());
  // In a small mini player there is no room above the controls: better over them than cut off.
  const int top = std::max(edgeInset(), controls_->y() - kBarGap - size.height());
  nextBar_->setGeometry(QRect(QPoint(controls_->geometry().right() + 1 - size.width(), top), size));
}

// While there is nothing to play: at the start, and after an error.
bool MainWindow::canOfferUnfinished() const {
  return resume_ && settings_.resumePlayback && settings_.showUnfinished && load_ == Load::None;
}

void MainWindow::offerUnfinished() {
  if (canOfferUnfinished()) {
    unfinished_->load(resume_);
    if (!startReady_) QTimer::singleShot(kStartPatienceMs, this, &MainWindow::showStartScreen);
  } else {
    unfinished_->clear();
    showStartScreen();
  }
}

void MainWindow::showStartScreen() {
  if (std::exchange(startReady_, true)) return;
  layoutStartScreen();
}

void MainWindow::layoutStartScreen() {
  const int inset = edgeInset();
  QRect space(inset, osdTop(), controls_->width(), controls_->y() - inset - osdTop());
  const bool error = !lastError_.isEmpty();
  StartLayout start;
  int taken = 0;
  if (error) {
    // More important. The list goes below it, if there is room for both.
    space.setTop(space.top() + StageView::kErrorHeight + kBarGap);
    start.list = QRect(QPoint(0, 0), continueList_->preferredSize(space.size()));
    if (!start.list.isEmpty()) {
      start.list.moveCenter(space.center());
      start.list.moveBottom(space.bottom());
      taken = start.list.height() + kBarGap;
    }
  } else if (load_ == Load::None && startReady_) {
    const QSize list =
        continueList_->preferredSize({startListWidth(space.width()), space.height()});
    start = layoutStart(space, list, *openButton_);
    // In a narrow window the list makes room for what happens to a held video.
    if (dropTarget_ && start.compactButton) start = layoutStart(space, {}, *openButton_);
  }
  if (!start.list.isEmpty()) continueList_->setGeometry(start.list);
  continueList_->setVisible(!start.list.isEmpty());
  if (!start.button.isEmpty()) {
    openButton_->setCompact(start.compactButton);
    openButton_->setGeometry(start.button);
  }
  // While a file is held over the window, the stage says there what happens to it.
  openButton_->setVisible(!start.button.isEmpty() && !dropTarget_);
  stage_->setStart(start);
  stage_->setBottomInset(controls_->height() + inset + taken);
}

void MainWindow::onFileLoaded() {
  if (load_ == Load::Opening) load_ = Load::Loaded;
  skipped_ = 0;
  loadingTimer_.stop();
  lastError_.clear();
  stage_->hide();
  if (std::exchange(pauseWhenLoaded_, false)) controller_.pause();
  controls_->setPaused(engine_->state().paused);  // the engine only reports changes
  updateTitle();
  updateSeekPreview();
  showControls();
}

void MainWindow::updateSeekPreview() {
  seekHint_->setPictureAspect(engine_->videoAspect());
  seekHint_->setPicturesOn(settings_.seekPreview && currentIsFile_ && load_ == Load::Loaded &&
                           core::showsVideo(engine_->tracks()));
}

void MainWindow::onFileFailed(const QString& message) {
  if (skipBrokenVideo()) return;
  load_ = Load::None;
  pauseWhenLoaded_ = false;
  updateSeekPreview();
  stopNextEpisode();
  loadingTimer_.stop();
  lastError_ = message;
  resumeKey_.clear();
  resumePath_.clear();
  controls_->setPaused(true);
  stage_->showError(tr("Cannot play “%1”").arg(displayName_), message);
  offerUnfinished();
  showControls();
  updateTitle();
}

void MainWindow::openFileDialog() {
  stopNextEpisode();
  const QString videos = extensionFilter(core::videoExtensions());
  const QString filter = tr("Videos (%1);;All files (*)").arg(videos);
  openLocations(QFileDialog::getOpenFileNames(this, tr("Open video"), lastDirectory_, filter));
}

void MainWindow::openSubtitleDialog() {
  stopNextEpisode();
  const QString subs = extensionFilter(core::manualSubtitleExtensions());
  const QString path = QFileDialog::getOpenFileName(
      this, tr("Load subtitle file"), lastDirectory_,
      tr("Subtitles (%1);;All files (*)").arg(subs));
  if (!path.isEmpty()) loadSubtitleFile(path);
}

void MainWindow::loadSubtitleFile(const QString& path) {
  if (!engine_->state().loaded) return;
  const QString fileName = QFileInfo(path).fileName();
  // "Movie.bn.srt" -> "bn": the last dot-separated token before the extension, if any.
  const std::string stem(core::fileStem(fileName.toStdString()));
  const std::size_t dot = stem.rfind('.');
  core::LanguageTag tag;
  std::string language;
  if (dot != std::string::npos && core::parseLanguageTag(stem.substr(dot + 1), &tag)) {
    language = tag.full;
  }
  lookUp([this, generation = generation_, path, fileName, language = std::move(language)] {
    const QString copy = unicodeCopy(path, language);
    const std::string known = !copy.isEmpty() && language.empty() ? "bn" : language;
    return [this, generation, file = copy.isEmpty() ? path : copy, fileName, known] {
      if (generation != generation_ || !engine_->state().loaded) return;  // for the video before
      engine_->addSubtitleFile(file.toStdString(), true, fileName.toStdString(), known);
      engine_->setSubtitlesVisible(true);
      showMessage(tr("Subtitle: %1").arg(fileName).toStdString());
    };
  });
}

void MainWindow::saveResumePosition() {
  if (resumeKey_.empty() || !resume_ || !settings_.resumePlayback) return;
  const core::PlaybackState& s = engine_->state();
  // Until the video is open, the engine still tells about the one before.
  if (!s.loaded || load_ != Load::Loaded) return;
  // Still on its way to where it continues: 0 would make the saved position be forgotten.
  if (s.position <= 0 && !positionKnown_) return;
  std::shared_ptr<ResumeService> resume = resume_;
  const std::string key = resumeKey_;
  const QString path = resumePath_;
  const double position = s.position;
  const double duration = s.duration;
  background::saves().start(
      [resume, key, path, position, duration, choices = controller_.choices()] {
        resume->record(key, path, position, duration, choices);
      });
}

void MainWindow::saveSession() {
  saveResumePosition();
  const bool sizeChanged =
      std::exchange(settings_.subtitleScale, engine_->state().subtitleScale) !=
      engine_->state().subtitleScale;
  const bool nightChanged = std::exchange(settings_.nightMode, engine_->state().nightMode) !=
                            engine_->state().nightMode;
  const bool lookChanged = std::exchange(settings_.subtitleLook, engine_->state().subtitleLook) !=
                           engine_->state().subtitleLook;
  if (settings_.rememberVolume) settings_.volume = engine_->state().volume;
  if (settings_.rememberVolume || sizeChanged || nightChanged || lookChanged) persistSettings();
}

void MainWindow::persistSettings() {
  if (!settingsStore_) return;
  std::shared_ptr<SettingsStore> store = settingsStore_;
  const AppSettings snapshot = settings_;
  background::saves().start([store, snapshot] { store->save(snapshot); });
}

void MainWindow::rememberAudioLanguage(const std::string& language) {
  const QString value = QString::fromStdString(language);
  if (value == settings_.audioLanguage) return;
  settings_.audioLanguage = value;
  if (!settingsStore_) return;
  std::shared_ptr<SettingsStore> store = settingsStore_;
  background::saves().start([store, value] { store->saveAudioLanguage(value); });
}

void MainWindow::rememberSecondSubtitleLanguage(const std::string& language) {
  const QString value = QString::fromStdString(language);
  if (value == settings_.secondSubtitleLanguage) return;
  settings_.secondSubtitleLanguage = value;
  if (!settingsStore_) return;
  background::saves().start(
      [store = settingsStore_, value] { store->saveSecondSubtitleLanguage(value); });
}

void MainWindow::applySettings(const AppSettings& settings) {
  const bool resumeTurnedOn = settings.resumePlayback && !settings_.resumePlayback;
  const bool offeredUnfinished = canOfferUnfinished();
  // Not among the dialog's options.
  const QString audioLanguage = settings_.audioLanguage;
  const QString secondLanguage = settings_.secondSubtitleLanguage;
  const QString audioDevice = settings_.audioDevice;
  const bool otherLanguage = settings.uiLanguage != settings_.uiLanguage;
  settings_ = settings;
  settings_.audioLanguage = audioLanguage;
  settings_.secondSubtitleLanguage = secondLanguage;
  settings_.volume = engine_->state().volume;
  settings_.audioDevice = audioDevice;
  settings_.subtitleScale = engine_->state().subtitleScale;
  settings_.subtitleLook = engine_->state().subtitleLook;
  settings_.nightMode = engine_->state().nightMode;
  persistSettings();
  if (otherLanguage) applyUiLanguage(settings_.uiLanguage);
  updateSeekPreview();
  if (canOfferUnfinished() != offeredUnfinished) offerUnfinished();
  // Turning resume on mid-video: start tracking the current file from now on.
  if (resumeTurnedOn && engine_->state().loaded) {
    showMessage(tr("Resume is on: this video will continue from here next time").toStdString());
  }
}

void MainWindow::openSettings() {
  stopNextEpisode();
  SettingsOffers offers;
  offers.updates = updater_ && updater_->enabled();
  offers.aboveOnWayland = xwaylandCouldKeepOnTop();
  if (appEntry_) offers.appEntry = appEntryExists_;
  SettingsDialog dialog(settings_, offers, this);
  connect(&dialog, &SettingsDialog::checkNowRequested, this, [this] { checkForUpdates(true); });
  connect(&dialog, &SettingsDialog::forgetPositionsRequested, this, [this] {
    if (!resume_) return;
    unfinished_->clear();
    std::shared_ptr<ResumeService> resume = resume_;
    background::saves().start([resume] { resume->clear(); });
  });
  Veil veil(this);
  if (osd_->isVisible()) osd_->raise();
  glass_->track(&dialog, SettingsDialog::kRadius);
  if (dialog.exec() != QDialog::Accepted) return;
  applySettings(dialog.settings(settings_));
  if (appEntry_ && dialog.wantsAppEntry() != appEntryExists_) setAppEntry(dialog.wantsAppEntry());
}

void MainWindow::openFromAnotherLaunch(const QStringList& locations,
                                       const QByteArray& activationToken) {
  openLocations(locations);
  // Wayland compositors only let a window come forward with the token the launcher gave the
  // new process. Qt Wayland uses (and clears) XDG_ACTIVATION_TOKEN on the next activation.
  if (!activationToken.isEmpty() && QGuiApplication::platformName() == QLatin1String("wayland")) {
    qputenv("XDG_ACTIVATION_TOKEN", activationToken);
  }
  if (isMinimized()) setWindowState(windowState() & ~Qt::WindowMinimized);
  show();
  raise();
  activateWindow();
}

bool MainWindow::isFullscreen() const {
  return isFullScreen() && !fullscreenTransition_->isLeaving();
}

void MainWindow::setFullscreen(bool fullscreen) {
  if (fullscreen == isFullscreen()) return;
  if (fullscreen) {
    if (!isFullScreen()) wasMaximized_ = isMaximized();
    rememberFrame();
    fullscreenTransition_->enter([this] {
      showFullScreen();
      glass_->flush();
    });
  } else {
    fullscreenTransition_->leave([this] {
      wasMaximized_ ? showMaximized() : showNormal();
      glass_->flush();
    });
  }
  updateFullscreenControls();
}

bool MainWindow::canStayOnTop() const { return chobi::canStayOnTop(); }

bool MainWindow::canAllowStayOnTop() const {
  return !chobi::canStayOnTop() && xwaylandCouldKeepOnTop();
}

void MainWindow::setAlwaysOnTop(bool onTop) {
  if (onTop == onTop_ || !canStayOnTop()) return;
  onTop_ = onTop;
  setStaysOnTop(this, onTop);
}

void MainWindow::setMiniPlayer(bool mini) {
  if (mini == mini_ || isMinimized()) return;
  mini ? enterMiniPlayer() : leaveMiniPlayer();
  controls_->setMini(mini_);
  updateFullscreenControls();
  layoutOverlays();
  if (!mini_ && std::exchange(updateBarWaits_, false)) updateBar_->show();
}

QRect MainWindow::miniPlayerArea() {
  rememberFrame();
  return screen()->availableGeometry().marginsRemoved(frame_);
}

// Fullscreen has none, and on X11 it only comes back a while after leaving that.
void MainWindow::rememberFrame() {
  if (!isFullScreen() && windowHandle()) frame_ = windowHandle()->frameMargins();
}

void MainWindow::enterMiniPlayer() {
  fullscreenTransition_->finishNow();
  const bool normal = !isMaximized() && !isFullScreen();
  beforeMini_ = {normal || !normalGeometry().isValid() ? geometry() : normalGeometry(),
                 isFullScreen() ? wasMaximized_ : isMaximized(), isFullScreen(), onTop_};
  const QRect area = miniPlayerArea();  // of the screen it is on now
  mini_ = true;
  setMinimumSize(core::kMiniMinWidth, core::kMiniMinHeight);
  if (!normal) showNormal();
  miniAspect_ = engine_->videoAspect();
  setGeometry(toRect(core::miniPlayerPlace(toBox(area), miniAspect_)));
  // Wayland answers the change to a normal window later, and then Qt goes back to its size.
  const bool wayland = QGuiApplication::platformName() == QLatin1String("wayland");
  miniSize_ = !normal && wayland ? size() : QSize();
  setAlwaysOnTop(true);
}

void MainWindow::leaveMiniPlayer() {
  mini_ = false;
  miniSize_ = QSize();
  if (isMaximized() || isFullScreen()) showNormal();
  QRect home = beforeMini_.geometry;
  // The monitor it was on may be gone.
  if (!QGuiApplication::screenAt(home.center())) {
    home = toRect(core::movedInto(toBox(home), toBox(miniPlayerArea())));
  }
  setGeometry(home);
  setMinimumSize(kMinimumSize);
  setAlwaysOnTop(beforeMini_.onTop);
  // At once, not as FullscreenTransition does it: that would start from the mini player.
  if (beforeMini_.fullscreen) {
    wasMaximized_ = beforeMini_.maximized;
    showFullScreen();
  } else if (beforeMini_.maximized) {
    showMaximized();
  }
}

void MainWindow::fitMiniPlayer() {
  const double aspect = engine_->videoAspect();
  // Whole pixels change the shape a little with every size of the window. That isn't a new video.
  if (!mini_ || isMinimized() || aspect <= 0 || std::fabs(aspect - miniAspect_) < aspect * 0.02) {
    return;
  }
  miniAspect_ = aspect;
  const QRect place =
      toRect(core::miniPlayerReshaped(toBox(geometry()), toBox(miniPlayerArea()), aspect));
  if (!miniSize_.isEmpty()) miniSize_ = place.size();
  setGeometry(place);
}

void MainWindow::takeScreenshot() {
  if (load_ != Load::Loaded) return;  // still the picture of the video before, under a new name
  const core::PlaybackState& s = engine_->state();
  std::string title = screenshotTitle(currentLocation_, currentIsFile_,
                                      QString::fromStdString(s.mediaTitle));
  lookUp(background::pictures(), [this, generation = generation_, folder = screenshotFolder_,
                                  title = std::move(title), seconds = s.position] {
    auto file = std::make_shared<EmptyFile>(EmptyFile{createScreenshotFile(folder, title, seconds)});
    return [this, generation, file] {
      if (!file->path.isEmpty() && generation == generation_) {
        // From here on the engine takes care of it.
        engine_->takeScreenshot(std::exchange(file->path, {}).toStdString());
      } else {
        onScreenshotFinished({}, false);
      }
    };
  });
}

void MainWindow::onScreenshotFinished(const QString& path, bool saved) {
  if (saved) {
    showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(path)).toStdString());
    return;
  }
  showMessage(tr("Could not save the screenshot").toStdString());
  if (path.isEmpty()) return;
  background::saves().start([path] { QFile::remove(path); });  // still empty
}

void MainWindow::saveClip() {
  if (load_ != Load::Loaded || isSavingClip()) return;
  const core::PlaybackState& s = engine_->state();
  std::string title = screenshotTitle(currentLocation_, currentIsFile_,
                                      QString::fromStdString(s.mediaTitle));
  clip_ = Clip::Saving;
  clipShare_ = 0;
  showClipProgress();
  lookUp(background::pictures(), [this, generation = generation_, folder = clipFolder_,
                                  title = std::move(title), start = s.loopStart, end = s.loopEnd] {
    auto file = std::make_shared<EmptyFile>(EmptyFile{createClipFile(folder, title, start, end)});
    return [this, generation, file, start, end] {
      if (!file->path.isEmpty() && generation == generation_ && clip_ == Clip::Saving) {
        // From here on the engine takes care of it.
        engine_->saveClip(std::exchange(file->path, {}).toStdString(), start, end);
      } else {
        onClipFinished({}, false);
      }
    };
  });
}

void MainWindow::showClipProgress() {
  showMessage(tr("Saving the clip: %1%").arg(std::floor(clipShare_ * 100)).toStdString());
  osdFollowsClip_ = true;
}

void MainWindow::cancelClip() {
  if (!isSavingClip()) return;
  clip_ = Clip::Cancelled;
  engine_->cancelClip();
}

void MainWindow::onClipFinished(const QString& path, bool saved) {
  const bool cancelled = std::exchange(clip_, Clip::None) == Clip::Cancelled;
  if (saved) {
    showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(path)).toStdString());
    return;
  }
  showMessage((cancelled ? tr("Clip cancelled") : tr("Could not save the clip")).toStdString());
  if (path.isEmpty()) return;
  background::saves().start([path] { QFile::remove(path); });  // if the engine never started
}

void MainWindow::minimize() {
  stopNextEpisode();
  saveSession();
  fullscreenTransition_->finishNow();
  showMinimized();
}

void MainWindow::requestOpenFile() { QTimer::singleShot(0, this, &MainWindow::openFileDialog); }

void MainWindow::requestQuit() { close(); }

void MainWindow::showMessage(const std::string& text) {
  osdFollowsPosition_ = false;
  osdFollowsClip_ = false;
  setOsdText(QString::fromStdString(text));
  osd_->show();
  osd_->raise();
  osdTimer_.start();
}

void MainWindow::showPosition() {
  const core::PlaybackState& s = engine_->state();
  showMessage(core::formatPosition(s.position, s.duration));
  osdFollowsPosition_ = true;
}

void MainWindow::setOsdText(const QString& text) {
  if (text == osd_->text()) return;
  osd_->setText(text);
  layoutOsd();
}

QString MainWindow::centerText() const { return stage_->isVisible() ? stage_->text() : QString(); }

QString MainWindow::osdText() const { return osd_->isVisible() ? osd_->text() : QString(); }

QString MainWindow::nextEpisodeText() const {
  return nextBar_->isVisible() ? nextBar_->text() : QString();
}

bool MainWindow::controlsVisible() const { return controls_->isVisible(); }

bool MainWindow::titleBarVisible() const { return titleBar_->isVisible(); }

QString MainWindow::shownTitle() const {
  const QString title = QString::fromStdString(engine_->state().mediaTitle);
  // Until the next video is on its way, the engine still has the name of the one before.
  return title.isEmpty() || load_ == Load::Probing ? displayName_ : title;
}

void MainWindow::updateTitle() {
  const QString title = shownTitle();
  setWindowTitle(title.isEmpty() ? QStringLiteral("Chobi") : title + QStringLiteral(" — Chobi"));
  titleBar_->setTitle(title.isEmpty() ? QStringLiteral("Chobi") : title);
  updateMediaSession(title);
}

void MainWindow::showControls() {
  controls_->show();
  controls_->raise();
  if (isFullscreen()) setTitleBarVisible(true);
  updateSubtitleFloor();
  video_->unsetCursor();
  unsetCursor();
  if (controlsMayHide()) hideTimer_.start();
}

// In fullscreen also while paused, so the whole picture can be seen.
bool MainWindow::controlsMayHide() const {
  const core::PlaybackState& s = engine_->state();
  return s.loaded && (!s.paused || isFullscreen());
}

void MainWindow::maybeHideControls() {
  if (!controlsMayHide()) return;
  // Moves on the bars aren't reported here. A mouse that only rests there, as after a click on the
  // fullscreen button, doesn't keep them.
  const bool usingBars =
      mouseMoved(QCursor::pos()) && (controls_->underMouse() || titleBar_->underMouse());
  if (usingBars || !nextBar_->isHidden() ||  // it sits on top of the control bar
      controls_->isInteracting() || QApplication::activePopupWidget()) {
    hideTimer_.start();
    return;
  }
  controls_->hide();
  setTitleBarVisible(false);
  updateSubtitleFloor();
  video_->setCursor(Qt::BlankCursor);
  setCursor(Qt::BlankCursor);
}

// Qt also reports a mouse that stays where it is, for example when the bar below it hides: that must
// not bring the bar back. With a scaled display the same place may differ by a pixel.
bool MainWindow::mouseMoved(const QPoint& position) {
  constexpr int kStill = 2;
  if ((position - mouse_).manhattanLength() <= kStill) return false;
  mouse_ = position;
  return true;
}

// Clicking or turning the wheel on the bars keeps them, also with a mouse that stays in place.
bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
  switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::Wheel:
      if (hideTimer_.isActive()) hideTimer_.start();
      break;
    default: break;
  }
  return QWidget::eventFilter(watched, event);
}

void MainWindow::updateFullscreenControls() {
  controls_->setFullscreen(isFullscreen());
  if (controls_->isHidden() && !controlsMayHide()) showControls();  // left fullscreen while paused
  if (!controls_->isHidden() && controlsMayHide()) hideTimer_.start();
  setTitleBarVisible(isFullscreen() && controls_->isVisible());
}

void MainWindow::setTitleBarVisible(bool visible) {
  if (titleBar_->isHidden() == !visible) return;
  titleBar_->setVisible(visible);
  if (visible) titleBar_->raise();
  layoutOverlays();  // the OSD moves below the title bar while it is shown
}

QRect MainWindow::contentRect() const {
  return contentSize_.isValid() ? QRect(QPoint(0, 0), contentSize_) : rect();
}

int MainWindow::edgeInset() const {
  return mini_ ? 8 : contentRect().width() < 560 ? 12 : 18;
}

void MainWindow::layoutOverlays() {
  const QRect content = contentRect();
  if (auto* surface = dynamic_cast<IVideoSurface*>(video_)) {
    surface->setPictureSize(contentSize_);
  }
  video_->setGeometry(rect());
  const int inset = edgeInset();
  const int barWidth = content.width() - 2 * inset;
  const int barHeight = controls_->preferredHeight(barWidth);
  controls_->setGeometry(inset, content.height() - inset - barHeight, barWidth, barHeight);
  stage_->setGeometry(content);

  int top = inset;
  // It would cover half of the mini player. It comes back afterwards.
  if (updateBar_ && mini_ && !updateBar_->isHidden()) {
    updateBarWaits_ = true;
    updateBar_->hide();
  }
  if (updateBar_ && !updateBar_->isHidden()) {
    const int updateHeight = updateBar_->preferredHeight(barWidth);
    updateBar_->setGeometry(inset, top, barWidth, updateHeight);
    top += updateHeight + kBarGap;
  }
  titleBar_->setGeometry(inset, top, barWidth, TitleBar::kHeight);
  layoutStartScreen();
  layoutOsd();
  layoutNextEpisode();
  updateSubtitleFloor();
}

int MainWindow::osdTop() const {
  int top = edgeInset();
  if (updateBar_ && !updateBar_->isHidden()) top += updateBar_->height() + kBarGap;
  if (!titleBar_->isHidden()) top += titleBar_->height() + kBarGap;
  return top;
}

void MainWindow::layoutOsd() {
  osd_->setMaximumTextWidth(contentRect().width() - 2 * edgeInset() - 36);
  osd_->setGeometry(QRect(QPoint(edgeInset(), osdTop()), osd_->sizeHint()));
}

void MainWindow::updateSubtitleFloor() {
  // mpv leaves a margin of its own (sub-margin-y: 34 of 720) below the text; the rest of the
  // way up to just above the control bar is ours.
  int floor = 100;
  const int height = contentRect().height();
  if (!controls_->isHidden() && height > 0) {
    const double needed = static_cast<double>(height - controls_->y() + 8) / height;
    floor -= static_cast<int>(std::ceil(std::max(0.0, needed - 34.0 / 720) * 100));
  }
  engine_->setSubtitleFloor(std::max(floor, 0));
  // The second subtitle, at the top, goes below the bars there.
  const bool barsAbove = !titleBar_->isHidden() || (updateBar_ && !updateBar_->isHidden());
  const double covered = barsAbove && height > 0 ? static_cast<double>(osdTop()) / height : 0;
  engine_->setSubtitleCeiling(static_cast<int>(std::ceil(std::min(covered, 0.5) * 100)));
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
  const core::Key key = pressedKey(*event);
  const core::Action action = core::actionForKey(key, toCoreModifiers(event->modifiers()));
  // One press must not count twice.
  const bool handledElsewhere =
      core::isMediaKey(key) && mediaControls_ && mediaControls_->takesKeys();
  if (action == core::Action::None || handledElsewhere) {
    QWidget::keyPressEvent(event);
    return;
  }
  event->accept();
  if (event->isAutoRepeat()) {
    if (repeatable(action)) controller_.trigger(action);  // holding Space must not flicker
    return;
  }
  stopSeekRepeat();  // like mpv, any other key press ends the repeat
  if (action == core::Action::SeekBackward || action == core::Action::PreviousChapter ||
      action == core::Action::PreviousFrame || action == core::Action::PreviousSubtitleLine ||
      action == core::Action::RepeatSubtitleLine || action == core::Action::Pause ||
      action == core::Action::Stop) {
    stopNextEpisode();
  }
  controller_.trigger(action);
  if (isSeek(action)) {
    seekRepeatAction_ = action;
    seekRepeatKey_ = event->key();
    seekRepeatsDone_ = 0;
    seekRepeatClock_.start();
    seekRepeatTimer_.start(kSeekRepeatDelayMs);
  }
}

void MainWindow::keyReleaseEvent(QKeyEvent* event) {
  if (!event->isAutoRepeat() && event->key() == seekRepeatKey_) stopSeekRepeat();
  QWidget::keyReleaseEvent(event);
}

void MainWindow::focusOutEvent(QFocusEvent* event) {
  stopSeekRepeat();  // the key release would go to another window
  QWidget::focusOutEvent(event);
}

void MainWindow::repeatSeek() {
  // The repeats due by now at mpv's rate, so a busy GUI thread doesn't slow holding down.
  // A long stall drops its backlog (at most 2 extra) instead of jumping far ahead.
  const qint64 due =
      1 + (seekRepeatClock_.elapsed() - kSeekRepeatDelayMs) * kSeekRepeatRate / 1000;
  for (int n = 0; seekRepeatsDone_ < due && n < 3; ++n, ++seekRepeatsDone_) {
    controller_.trigger(seekRepeatAction_);
  }
  seekRepeatsDone_ = std::max(seekRepeatsDone_, due);
  seekRepeatTimer_.start(1000 / kSeekRepeatRate);
}

void MainWindow::stopSeekRepeat() {
  seekRepeatTimer_.stop();
  seekRepeatAction_ = core::Action::None;
  seekRepeatKey_ = 0;
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
  if (!event->mimeData()->hasUrls()) return;
  event->acceptProposedAction();
  const QList<QUrl> urls = event->mimeData()->urls();
  // No promises for subtitles, folders and the like. Other files are still tried when dropped.
  setDropTarget(std::any_of(urls.begin(), urls.end(), isPlayable));
}

void MainWindow::dragLeaveEvent(QDragLeaveEvent*) { setDropTarget(false); }

void MainWindow::setDropTarget(bool on) {
  if (on == dropTarget_) return;
  dropTarget_ = on;
  stage_->setDropTarget(on);
  layoutStartScreen();
}

void MainWindow::dropEvent(QDropEvent* event) {
  setDropTarget(false);
  const QList<QUrl> urls = event->mimeData()->urls();
  if (urls.isEmpty()) return;
  const std::optional<MediaSource> source = mediaSourceFromUrl(urls.first());
  if (!source) {
    showMessage(tr("Unsupported drop").toStdString());
    return;
  }
  event->acceptProposedAction();
  const QString ext = lowerSuffix(source->location);
  if (source->isLocalFile && engine_->state().loaded &&
      std::none_of(urls.begin(), urls.end(), isPlayable) &&
      core::isManualSubtitleExtension(ext.toStdString())) {
    loadSubtitleFile(source->location);
    return;
  }
  QStringList locations;
  for (const QUrl& url : urls) {
    if (const auto s = mediaSourceFromUrl(url)) locations << s->location;  // decoded from the URL
  }
  openLocations(locations);
  activateWindow();
}

void MainWindow::mousePressEvent(QMouseEvent* event) {
  // Presses the video surface ignores land here. Controls and the update bar keep theirs.
  QWidget* hit = childAt(event->position().toPoint());
  if (event->button() == Qt::LeftButton && !isFullScreen() &&
      (!hit || hit == video_ || hit == continueList_)) {
    dragPending_ = true;
    dragStart_ = event->globalPosition().toPoint();
  }
  QWidget::mousePressEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent* event) {
  if (mouseMoved(event->globalPosition().toPoint())) showControls();
  // Dragging the picture moves the window like its title bar does. The threshold keeps
  // clicks and double-clicks (fullscreen) from turning into moves.
  if (dragPending_ && event->buttons().testFlag(Qt::LeftButton) &&
      (event->globalPosition().toPoint() - dragStart_).manhattanLength() >=
          QApplication::startDragDistance()) {
    dragPending_ = false;
    if (QWindow* handle = windowHandle()) handle->startSystemMove();
  }
  QWidget::mouseMoveEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent* event) {
  dragPending_ = false;
  QWidget::mouseReleaseEvent(event);
}

void MainWindow::mouseDoubleClickEvent(QMouseEvent* event) {
  // The first of the two clicks was on the list, which is gone by now.
  if (listClicked_.isValid() && listClicked_.elapsed() < QApplication::doubleClickInterval()) return;
  if (event->button() == Qt::LeftButton) controller_.toggleFullscreen();
}

void MainWindow::wheelEvent(QWheelEvent* event) {
  wheelAccumulator_ += event->angleDelta().y();
  while (wheelAccumulator_ >= 120) {
    controller_.trigger(core::Action::VolumeUp);
    wheelAccumulator_ -= 120;
  }
  while (wheelAccumulator_ <= -120) {
    controller_.trigger(core::Action::VolumeDown);
    wheelAccumulator_ += 120;
  }
  event->accept();
}

std::unique_ptr<GlassMenu> MainWindow::buildContextMenu() {
  const core::PlaybackState& state = engine_->state();
  auto menu = std::make_unique<GlassMenu>(this);
  GlassMenu* m = menu.get();
  glass_->track(m, GlassMenu::kRadius);

  auto* tiles = new MenuTiles(
      {{glyphIcon(Glyph::Folder, theme::kAccentText), tr("Open…"), QStringLiteral("Ctrl+O")},
       {glyphIcon(isFullscreen() ? Glyph::ExitFullscreen : Glyph::Fullscreen, theme::kAccentText),
        mini_            ? tr("Exit mini player")
        : isFullscreen() ? tr("Exit fullscreen")
                         : tr("Fullscreen"),
        QStringLiteral("F")}});
  connect(tiles, &MenuTiles::triggered, this, [this, m](int tile) {
    m->close();
    // Like any other menu entry, act once the menu is gone.
    QMetaObject::invokeMethod(
        this,
        [this, tile] {
          if (tile == 0) {
            openFileDialog();
          } else {
            controller_.toggleFullscreen();
          }
        },
        Qt::QueuedConnection);
  });
  auto* top = new QWidgetAction(m);
  top->setDefaultWidget(tiles);
  m->addAction(top);

  // What is playing now, next to each submenu's name.
  QString audio, subtitles = tr("Off");
  for (const core::Track& t : engine_->tracks()) {
    if (!t.selected) continue;
    const QString name = languageOf(t);
    if (t.type == core::TrackType::Audio) audio = name;
    if (t.type == core::TrackType::Subtitle && state.subtitlesVisible) subtitles = name;
  }
  const std::vector<core::Chapter>& chapters = engine_->chapters();
  QString chapter;
  if (const auto current = core::chapterAt(chapters, state.position)) {
    chapter = tr("%1 of %2").arg(*current + 1).arg(chapters.size());
  }
  const bool video = state.loaded && core::showsVideo(engine_->tracks());
  QString picture;
  if (video) {
    if (state.rotation != 0) picture = QString::number(state.rotation) + QChar(0xB0);
    if (state.zoom != 1) picture = QString::number(std::lround(state.zoom * 100)) + QLatin1Char('%');
    for (const core::AspectRatio& ratio : core::kAspectRatios) {
      if (state.aspectRatio > 0 && ratio.value == state.aspectRatio) {
        picture = QString::fromLatin1(ratio.name);
      }
    }
    if (state.fillScreen) picture = tr("Fill screen");
  }
  const QString sleep = sleep_ == Sleep::Minutes      ? tr("%1 min").arg(sleepMinutesLeft())
                        : sleep_ == Sleep::EndOfVideo ? tr("End of video")
                                                      : QString();
  const struct {
    GlassMenu* menu;
    Glyph glyph;
    QString title, value;
  } submenus[] = {{audioMenu_, Glyph::AudioTrack, tr("Audio"), audio},
                  {subtitleMenu_, Glyph::Subtitles, tr("Subtitles"), subtitles},
                  {speedMenu_, Glyph::Speed, tr("Speed"), speedText(state.speed)},
                  {chapterMenu_, Glyph::Chapters, tr("Chapters"), chapter},
                  {pictureMenu_, Glyph::Picture, tr("Picture"), picture},
                  {sleepMenu_, Glyph::Sleep, tr("Sleep timer"), sleep}};
  for (const auto& s : submenus) {
    if (s.menu == chapterMenu_ && chapters.empty()) continue;
    s.menu->setIcon(glyphIcon(s.glyph, theme::kAccentText, theme::kOnAccent));
    s.menu->setTitle(s.value.isEmpty() ? s.title : s.title + QLatin1Char('\t') + s.value);
    m->addMenu(s.menu);
  }
  pictureMenu_->menuAction()->setEnabled(video);

  QWidgetAction* gap = new QWidgetAction(m);
  auto* spacer = new QWidget;
  spacer->setFixedHeight(6);
  gap->setDefaultWidget(spacer);
  gap->setEnabled(false);
  m->addAction(gap);

  const auto add = [this, m](Glyph glyph, const QString& text, auto slot) {
    QAction* action = m->addAction(glyphIcon(glyph, theme::kDimText), text);
    connect(action, &QAction::triggered, this, slot);
    return action;
  };
  if (hasNeighbours()) {
    add(Glyph::Next, tr("Next video\tN"), [this] { requestAdjacentFile(true); });
    add(Glyph::Previous, tr("Previous video\tP"), [this] { requestAdjacentFile(false); });
  }
  add(Glyph::Queue, tr("Queue…\tU"), [this] { showQueue(); });
  add(Glyph::Repeat,
      state.loopStart < 0 ? tr("Repeat from here\tL")
      : state.loopEnd < 0 ? tr("Repeat up to here\tL")
                          : tr("Stop repeating\tL"),
      [this] { controller_.cycleLoop(); })
      ->setEnabled(state.loaded);
  add(Glyph::Screenshot, tr("Screenshot\tC"), [this] { controller_.takeScreenshot(); })
      ->setEnabled(video);
  if (isSavingClip()) {
    add(Glyph::Clip, tr("Cancel the clip"), [this] { cancelClip(); });
  } else {
    add(Glyph::Clip, tr("Save clip\tV"), [this] { controller_.saveClip(); })->setEnabled(video);
  }
  if (canStayOnTop() || canAllowStayOnTop()) {  // the second says where to allow it
    QAction* onTop =
        add(Glyph::OnTop, tr("Always on top\tT"), [this] { controller_.toggleAlwaysOnTop(); });
    // Checked, a tick takes the place of the icon.
    onTop->setCheckable(onTop_);
    onTop->setChecked(onTop_);
  }
  if (!mini_) {  // the large button on top leaves it
    add(Glyph::MiniPlayer, tr("Mini player\tI"), [this] { controller_.toggleMiniPlayer(); });
  }
  add(Glyph::Keyboard, tr("Keyboard shortcuts\t?"), [this] { showShortcuts(); });
  add(Glyph::Settings, tr("Settings…"), [this] { openSettings(); });
  m->addSeparator();
  add(Glyph::Close, tr("Quit\tCtrl+Q"), [this] { close(); });
  return menu;
}

void MainWindow::contextMenuEvent(QContextMenuEvent* event) {
  const std::unique_ptr<GlassMenu> menu = buildContextMenu();
  if (const QScreen* on = QGuiApplication::screenAt(event->globalPos())) {
    menu->fitInto(on->availableGeometry().height());
  }
  menu->exec(event->globalPos());
}

void MainWindow::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  layoutOverlays();
  if (!miniSize_.isEmpty() && size() != miniSize_) {
    const QSize wanted = std::exchange(miniSize_, QSize());
    QTimer::singleShot(0, this, [this, wanted] {
      if (mini_) resize(wanted);
    });
  }
}

void MainWindow::showEvent(QShowEvent* event) {
  theme::darkenTitleBar(this);
  QWidget::showEvent(event);
}

void MainWindow::changeEvent(QEvent* event) {
  if (event->type() == QEvent::LanguageChange) {
    // Other words, other widths. The button hears of it after its window.
    QMetaObject::invokeMethod(this, &MainWindow::layoutStartScreen, Qt::QueuedConnection);
  }
  if (event->type() == QEvent::WindowStateChange) {
    updateFullscreenControls();
    if (isMinimized()) stopNextEpisode();
    if (mini_ && isMaximized()) {
      // From the title bar or with Win+Up: a large window, so no mini player any more.
      QMetaObject::invokeMethod(this, [this] {
        if (!mini_ || !isMaximized()) return;
        beforeMini_.maximized = true;
        beforeMini_.fullscreen = false;
        setMiniPlayer(false);
      }, Qt::QueuedConnection);
    }
    // The video may have changed while it was minimized.
    if (mini_) QTimer::singleShot(0, this, &MainWindow::fitMiniPlayer);
  }
  QWidget::changeEvent(event);
}

void MainWindow::closeEvent(QCloseEvent* event) {
  stopNextEpisode();
  pendingSteps_ = 0;
  saveSession();
  sessionSaved_ = true;
  background::saves().waitForDone();
  event->accept();
}

}  // namespace chobi
