// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <QElapsedTimer>
#include <QMargins>
#include <QTimer>
#include <QWidget>

#include "app/MediaProbe.h"
#include "app/Settings.h"
#include "core/PlaybackController.h"

class QMenu;
class QThreadPool;

namespace chobi {

class AppEntry;
class ContinueList;
class ControlsBar;
class FullscreenTransition;
class GlassLabel;
class GlassMenu;
class GlassTracker;
class InstanceServer;
class MediaControls;
class MediaSession;
class NextEpisodeBar;
class OpenButton;
class PlayerEngine;
class ResumeService;
class SeekHint;
class SettingsStore;
class StageView;
class TitleBar;
class UnfinishedVideos;
class UpdateBar;
class Updater;
class WakeLock;

class MainWindow final : public QWidget, public core::IWindowController {
  Q_OBJECT

 public:
  struct Services {
    std::shared_ptr<ResumeService> resume;        // null: no position memory
    std::shared_ptr<SettingsStore> settingsStore;  // null: settings aren't persisted
    AppSettings settings;                          // as loaded at startup
    std::vector<std::string> preferredLanguages;   // subtitle preference, ISO 639-1
    Updater* updater = nullptr;                    // null or disabled: no update UI
    InstanceServer* instance = nullptr;            // null: other launches open their own window
    WakeLock* wakeLock = nullptr;                  // null: the screen may turn off during a video
    int wakeReleaseMs = 10000;  // longer than the next-episode countdown and opening the file
    MediaControls* mediaControls = nullptr;  // null: media keys work only with the focus
    QString screenshotFolder = {};  // "": Chobi in the user's Pictures folder
    QString clipFolder = {};        // "": Chobi in the user's Videos folder
    std::shared_ptr<AppEntry> appEntry = nullptr;  // null: installed otherwise
  };

  // `videoSurface` becomes a child of the window.
  MainWindow(PlayerEngine* engine, QWidget* videoSurface, Services services,
             QWidget* parent = nullptr);
  ~MainWindow() override;

  const AppSettings& settings() const { return settings_; }
  void applySettings(const AppSettings& settings);  // takes effect now and is saved
  void openSettings();

  // Path, file:// URI or network URL. Safe to call while something else is playing.
  void openLocation(const QString& location);

  // A later launch (double-click in the file manager, "Open With") handed over its video:
  // play it here (empty: nothing new to play) and bring this window to the front.
  void openFromAnotherLaunch(const QString& location, const QByteArray& activationToken);

  // core::IWindowController
  bool isFullscreen() const override;
  void setFullscreen(bool fullscreen) override;
  void minimize() override;
  void requestOpenFile() override;
  void requestAdjacentFile(bool next) override;
  void requestQuit() override;
  void showMessage(const std::string& text) override;
  void showPosition() override;
  void rememberAudioLanguage(const std::string& language) override;
  void rememberSecondSubtitleLanguage(const std::string& language) override;
  void takeScreenshot() override;
  void saveClip() override;
  bool isSavingClip() const override { return clip_ != Clip::None; }
  void showClipProgress() override;
  bool canStayOnTop() const override;
  bool canAllowStayOnTop() const override;
  bool isAlwaysOnTop() const override { return onTop_; }
  void setAlwaysOnTop(bool onTop) override;
  bool isMiniPlayer() const override { return mini_; }
  void setMiniPlayer(bool mini) override;

  // Introspection for tests.
  QString currentLocation() const { return currentLocation_; }
  QString centerText() const;
  QString osdText() const;  // "" when hidden
  bool controlsVisible() const;
  bool titleBarVisible() const;
  QString updateBarText() const;  // "" when hidden
  QString nextEpisodeText() const;  // "" when hidden

 signals:
  void probeFinished();
  void folderListed();

 protected:
  void keyPressEvent(QKeyEvent* event) override;
  void keyReleaseEvent(QKeyEvent* event) override;
  void focusOutEvent(QFocusEvent* event) override;
  void dragEnterEvent(QDragEnterEvent* event) override;
  void dragLeaveEvent(QDragLeaveEvent* event) override;
  void dropEvent(QDropEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void contextMenuEvent(QContextMenuEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void changeEvent(QEvent* event) override;
  void closeEvent(QCloseEvent* event) override;

 private:
  void buildMenus();
  void connectEngine();
  void rebuildAudioMenu();
  void rebuildSubtitleMenu();
  void rebuildSecondSubtitleMenu();
  void addSubtitleSteppers(bool enabled);  // delay and size
  void addSoundControls(bool hasAudio);    // delay, volume boost and night mode
  void updateSeekPreview();
  void rebuildChapterMenu();
  void onChaptersChanged();
  void onScreenshotFinished(const QString& path, bool saved);
  void cancelClip();
  void onClipFinished(const QString& path, bool saved);
  void enterMiniPlayer();
  void leaveMiniPlayer();
  void rememberFrame();
  QRect miniPlayerArea();        // for the contents: the frame fits around it
  void fitMiniPlayer();          // to the shape of the video now playing
  void rebuildSpeedMenu();
  void rebuildPictureMenu();
  void lookUp(std::function<std::function<void()>()> job);
  void lookUp(QThreadPool& pool, std::function<std::function<void()>()> job);
  void onProbeFinished(quint64 generation, const ProbeResult& result);
  void listCurrentFolder();
  void onFolderListed(quint64 generation, const FolderListing& listing);
  bool canOfferNextEpisode() const;
  void lookForNextEpisode();
  void stopNextEpisode();
  void layoutNextEpisode();
  bool canOfferUnfinished() const;
  void offerUnfinished();
  void showStartScreen();
  void layoutStartScreen();
  void setDropTarget(bool on);
  void onFileLoaded();
  void onFileFailed(const QString& message);
  void openFileDialog();
  void openSubtitleDialog();
  void loadSubtitleFile(const QString& path);
  void saveResumePosition();
  void saveSession();  // resume position, volume, subtitle size and night mode, written off the UI thread
  void persistSettings();
  void showControls();
  void maybeHideControls();
  bool eventFilter(QObject* watched, QEvent* event) override;
  bool mouseMoved(const QPoint& position);  // since the last time it had
  bool controlsMayHide() const;
  void updateFullscreenControls();
  void setTitleBarVisible(bool visible);
  void setOsdText(const QString& text);
  void updateTitle();
  QRect contentRect() const;  // the whole window, except while fullscreen animates
  void layoutOverlays();
  int osdTop() const;
  void layoutOsd();
  int edgeInset() const;  // between the floating bars and the window's edge
  void updateSubtitleFloor();
  std::unique_ptr<GlassMenu> buildContextMenu();
  void connectMediaControls();
  void updateMediaSession(const QString& title);
  void triggerFromDesktop(core::Action action);
  void connectUpdater();
  void createUpdateBar();
  void lookForAppEntry();
  void setAppEntry(bool wanted);
  void checkForUpdates(bool userInitiated);
  void sayWhatUpdateBarHides();
  void restartIntoUpdate(const QString& executable);
  void quitForInstaller();
  void repeatSeek();
  void stopSeekRepeat();

  // Where lookups leave their results. They may outlive the window: see lookUp().
  struct Mailbox;
  std::shared_ptr<Mailbox> mailbox_;

  PlayerEngine* engine_;
  QWidget* video_;
  std::shared_ptr<ResumeService> resume_;
  std::shared_ptr<SettingsStore> settingsStore_;
  AppSettings settings_;
  std::vector<std::string> preferredLanguages_;
  core::PlaybackController controller_;
  Updater* updater_;
  InstanceServer* instance_;
  UpdateBar* updateBar_ = nullptr;
  NextEpisodeBar* nextBar_;
  UnfinishedVideos* unfinished_;
  ContinueList* continueList_;  // the above, while there is nothing else to show
  QElapsedTimer listClicked_;
  OpenButton* openButton_;
  bool startReady_ = false;  // else the pictures would jump aside when the list arrives
  bool dropTarget_ = false;  // a video is held over the window
  MediaControls* mediaControls_;
  MediaSession* mediaSession_ = nullptr;

  ControlsBar* controls_;
  TitleBar* titleBar_;  // fullscreen only
  GlassLabel* osd_;
  StageView* stage_;  // start screen, loading, errors
  SeekHint* seekHint_;
  GlassTracker* glass_;
  GlassMenu* audioMenu_;
  GlassMenu* subtitleMenu_;
  GlassMenu* secondSubtitleMenu_;  // inside that one
  GlassMenu* speedMenu_;
  GlassMenu* chapterMenu_;  // in the context menu only
  GlassMenu* pictureMenu_;
  QTimer hideTimer_;
  QPoint mouse_;  // on the screen, see mouseMoved()
  QTimer osdTimer_;
  bool osdFollowsPosition_ = false;
  bool osdFollowsClip_ = false;  // the same for the progress of a clip
  QTimer loadingTimer_;
  // Held ←/→ repeat on stock mpv's timing, not the desktop's (GNOME: 500 ms, then 33/s).
  QTimer seekRepeatTimer_;
  QElapsedTimer seekRepeatClock_;
  core::Action seekRepeatAction_ = core::Action::None;
  int seekRepeatKey_ = 0;
  qint64 seekRepeatsDone_ = 0;

  quint64 generation_ = 0;
  QString currentLocation_;
  bool currentIsFile_ = false;  // not a URL
  enum class Load { None, Probing, Opening, Loaded };
  Load load_ = Load::None;  // of the current location; the engine may still have the one before
  // One listing of the current video's folder at a time; these say what it is for.
  quint64 listingGeneration_ = 0;  // generation_ while one is under way
  int pendingSteps_ = 0;           // next (+) and previous (-) presses waiting for it
  bool offerPending_ = false;      // the video ended: offer the next episode
  QString nextEpisodePath_;
  QString displayName_;
  std::string resumeKey_;
  QString resumePath_;
  bool positionKnown_ = false;  // the engine reported one for this video
  std::vector<ExternalSubtitle> pendingSubtitles_;
  QString lastError_;
  QString lastDirectory_;
  FullscreenTransition* fullscreenTransition_;
  QSize contentSize_;  // invalid: the window's
  bool wasMaximized_ = false;
  bool onTop_ = false;
  bool mini_ = false;
  bool updateBarWaits_ = false;  // hidden while mini
  double miniAspect_ = 0;  // the video's shape the mini player has now
  QSize miniSize_;  // to go back to once; empty: nothing to do
  struct {
    QRect geometry;  // of the contents, neither maximized nor fullscreen
    bool maximized = false, fullscreen = false, onTop = false;
  } beforeMini_;
  QMargins frame_;  // the window's title bar and borders
  QString screenshotFolder_;
  QString clipFolder_;
  std::shared_ptr<AppEntry> appEntry_;  // null if Chobi can't add itself to the desktop's apps
  bool appEntryExists_ = false;
  enum class Clip { None, Saving, Cancelled } clip_ = Clip::None;
  double clipShare_ = 0;  // how much of it is saved
  bool sessionSaved_ = false;
  QString restartPath_;  // updated AppImage waiting for "Restart now"
  bool firstFramePending_ = false;
  int wheelAccumulator_ = 0;
  bool dragPending_ = false;  // left button went down on the picture; may become a window move
  QPoint dragStart_;          // global position of that press
};

}  // namespace chobi
