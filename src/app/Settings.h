// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>
#include <QtGlobal>
#include <QString>

#include "core/SubtitleLook.h"

namespace chobi {

struct AppSettings {
  bool resumePlayback = true;  // continue each video where it was stopped
  bool showUnfinished = true;  // list unfinished videos on the start screen (needs the above)
  bool autoPlayNext = true;    // at the end of an episode, continue with the next one
  bool seekPreview = true;     // a small picture over the seek bar
  bool rememberVolume = true;  // start new videos and sessions at the last volume
  double volume = 100;         // last volume (0..100), used when rememberVolume is on
  double subtitleScale = 1;     // last subtitle size, 1 is normal; no control in the dialog
  core::SubtitleLook subtitleLook;  // colour, background and height; set in the subtitle menu
  bool nightMode = false;       // even out loud and quiet sound; no control in the dialog
  bool checkForUpdates = true;  // look for a new release at most once a day
  qint64 lastUpdateCheck = 0;   // Unix seconds of the last completed check
  // Language of the audio track the user picked last (core::languageKey), "": never picked one.
  // save() leaves it alone, so another open window can't undo a choice; see saveAudioLanguage().
  QString audioLanguage;
  // The same for a second subtitle; "": none wanted.
  QString secondSubtitleLanguage;
  // Where the sound goes (core::AudioDevice::id), "": where the system sends it. save() leaves it
  // alone too.
  QString audioDevice;
  QString uiLanguage;  // "en" or "bn"; "": the system's
  // Linux: run through XWayland, where a window may stay above others. From the next start.
  bool aboveOnWayland = false;
  bool appEntryOffered = false;  // the user has answered whether Chobi goes to the app menu

  // Volume the engine should start with.
  double startupVolume() const;
};

// INI file in the user's config directory (Linux: ~/.config/Chobi/settings.ini,
// Windows: %LOCALAPPDATA%/Chobi/settings.ini). load() is one tiny read at startup; save() is
// thread-safe and is called from the thread pool so the UI thread never writes to disk.
class SettingsStore {
 public:
  explicit SettingsStore(QString filePath);

  AppSettings load() const;
  void save(const AppSettings& settings);
  void saveAudioLanguage(const QString& language);
  void saveSecondSubtitleLanguage(const QString& language);
  void saveAudioDevice(const QString& id);
  QString filePath() const { return path_; }

 private:
  void saveOne(const char* key, const QString& value);

  QString path_;
  mutable QMutex mutex_;
};

}  // namespace chobi
