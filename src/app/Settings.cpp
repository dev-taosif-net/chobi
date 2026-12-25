// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Settings.h"

#include <QMutexLocker>
#include <QSettings>

#include "core/Language.h"
#include "core/PlaybackController.h"

namespace chobi {
namespace {

constexpr char kResume[] = "playback/resume";
constexpr char kShowUnfinished[] = "playback/showUnfinished";
constexpr char kAutoPlayNext[] = "playback/autoPlayNext";
constexpr char kRememberVolume[] = "audio/rememberVolume";
constexpr char kVolume[] = "audio/volume";
constexpr char kAudioLanguage[] = "audio/language";
constexpr char kNightMode[] = "audio/nightMode";
constexpr char kSubtitleScale[] = "subtitles/scale";
constexpr char kCheckForUpdates[] = "updates/autoCheck";
constexpr char kLastUpdateCheck[] = "updates/lastCheck";

}  // namespace

double AppSettings::startupVolume() const { return rememberVolume ? core::clampVolume(volume) : 100.0; }

SettingsStore::SettingsStore(QString filePath) : path_(std::move(filePath)) {}

AppSettings SettingsStore::load() const {
  QMutexLocker lock(&mutex_);
  const QSettings ini(path_, QSettings::IniFormat);
  AppSettings s;
  s.resumePlayback = ini.value(kResume, s.resumePlayback).toBool();
  s.showUnfinished = ini.value(kShowUnfinished, s.showUnfinished).toBool();
  s.autoPlayNext = ini.value(kAutoPlayNext, s.autoPlayNext).toBool();
  s.rememberVolume = ini.value(kRememberVolume, s.rememberVolume).toBool();
  bool ok = false;
  const double volume = ini.value(kVolume, s.volume).toDouble(&ok);
  if (ok) s.volume = core::clampVolume(volume);
  s.audioLanguage = QString::fromStdString(
      core::languageKey(ini.value(kAudioLanguage).toString().toStdString()));
  const double scale = ini.value(kSubtitleScale, s.subtitleScale).toDouble(&ok);
  if (ok) s.subtitleScale = core::clampSubtitleScale(scale);
  s.nightMode = ini.value(kNightMode, s.nightMode).toBool();
  s.checkForUpdates = ini.value(kCheckForUpdates, s.checkForUpdates).toBool();
  s.lastUpdateCheck = ini.value(kLastUpdateCheck, s.lastUpdateCheck).toLongLong();
  return s;
}

void SettingsStore::save(const AppSettings& s) {
  QMutexLocker lock(&mutex_);
  QSettings ini(path_, QSettings::IniFormat);
  ini.setValue(kResume, s.resumePlayback);
  ini.setValue(kShowUnfinished, s.showUnfinished);
  ini.setValue(kAutoPlayNext, s.autoPlayNext);
  ini.setValue(kRememberVolume, s.rememberVolume);
  ini.setValue(kVolume, core::clampVolume(s.volume));
  ini.setValue(kSubtitleScale, core::clampSubtitleScale(s.subtitleScale));
  ini.setValue(kNightMode, s.nightMode);
  ini.setValue(kCheckForUpdates, s.checkForUpdates);
  ini.setValue(kLastUpdateCheck, s.lastUpdateCheck);
  ini.sync();
}

void SettingsStore::saveAudioLanguage(const QString& language) {
  QMutexLocker lock(&mutex_);
  QSettings ini(path_, QSettings::IniFormat);
  ini.setValue(kAudioLanguage, language);
  ini.sync();
}

}  // namespace chobi
