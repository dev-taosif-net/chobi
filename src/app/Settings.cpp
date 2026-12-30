// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Settings.h"

#include <QMutexLocker>
#include <QSettings>

#include "core/Language.h"
#include "core/PlaybackController.h"
#include "core/SubtitleLook.h"

namespace chobi {
namespace {

constexpr char kResume[] = "playback/resume";
constexpr char kShowUnfinished[] = "playback/showUnfinished";
constexpr char kAutoPlayNext[] = "playback/autoPlayNext";
constexpr char kSeekPreview[] = "playback/seekPreview";
constexpr char kRememberVolume[] = "audio/rememberVolume";
constexpr char kVolume[] = "audio/volume";
constexpr char kAudioLanguage[] = "audio/language";
constexpr char kNightMode[] = "audio/nightMode";
constexpr char kSubtitleScale[] = "subtitles/scale";
constexpr char kAudioDevice[] = "audio/device";
constexpr char kSubtitleColor[] = "subtitles/color";
constexpr char kSubtitleBackground[] = "subtitles/background";
constexpr char kSubtitleLift[] = "subtitles/lift";
constexpr char kSecondLanguage[] = "subtitles/secondLanguage";
constexpr char kUiLanguage[] = "ui/language";
constexpr char kAboveOnWayland[] = "window/aboveOnWayland";
constexpr char kAppEntryOffered[] = "desktop/appEntryOffered";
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
  s.seekPreview = ini.value(kSeekPreview, s.seekPreview).toBool();
  s.rememberVolume = ini.value(kRememberVolume, s.rememberVolume).toBool();
  bool ok = false;
  const double volume = ini.value(kVolume, s.volume).toDouble(&ok);
  if (ok) s.volume = core::clampVolume(volume);
  const auto language = [&ini](const char* key) {
    return QString::fromStdString(core::languageKey(ini.value(key).toString().toStdString()));
  };
  s.audioLanguage = language(kAudioLanguage);
  s.secondSubtitleLanguage = language(kSecondLanguage);
  s.uiLanguage = language(kUiLanguage);
  const double scale = ini.value(kSubtitleScale, s.subtitleScale).toDouble(&ok);
  if (ok) s.subtitleScale = core::clampSubtitleScale(scale);
  const auto key = [&ini](const char* name) { return ini.value(name).toString().toStdString(); };
  s.subtitleLook.color = core::indexOfKey(core::kSubtitleColors, key(kSubtitleColor));
  s.subtitleLook.background =
      core::indexOfKey(core::kSubtitleBackgrounds, key(kSubtitleBackground));
  s.subtitleLook.lift = qBound(0, ini.value(kSubtitleLift).toInt(), core::kMaxSubtitleLift);
  s.audioDevice = ini.value(kAudioDevice).toString();
  s.nightMode = ini.value(kNightMode, s.nightMode).toBool();
  s.aboveOnWayland = ini.value(kAboveOnWayland, s.aboveOnWayland).toBool();
  s.appEntryOffered = ini.value(kAppEntryOffered, s.appEntryOffered).toBool();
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
  ini.setValue(kSeekPreview, s.seekPreview);
  ini.setValue(kRememberVolume, s.rememberVolume);
  ini.setValue(kVolume, core::clampVolume(s.volume));
  ini.setValue(kSubtitleScale, core::clampSubtitleScale(s.subtitleScale));
  ini.setValue(kSubtitleColor, QLatin1String(core::kSubtitleColors[s.subtitleLook.color].key));
  ini.setValue(kSubtitleBackground,
               QLatin1String(core::kSubtitleBackgrounds[s.subtitleLook.background].key));
  ini.setValue(kSubtitleLift, s.subtitleLook.lift);
  ini.setValue(kNightMode, s.nightMode);
  ini.setValue(kUiLanguage, s.uiLanguage);
  ini.setValue(kAboveOnWayland, s.aboveOnWayland);
  ini.setValue(kAppEntryOffered, s.appEntryOffered);
  ini.setValue(kCheckForUpdates, s.checkForUpdates);
  ini.setValue(kLastUpdateCheck, s.lastUpdateCheck);
  ini.sync();
}

void SettingsStore::saveAudioLanguage(const QString& language) {
  saveOne(kAudioLanguage, language);
}

void SettingsStore::saveSecondSubtitleLanguage(const QString& language) {
  saveOne(kSecondLanguage, language);
}

void SettingsStore::saveAudioDevice(const QString& id) { saveOne(kAudioDevice, id); }

void SettingsStore::saveOne(const char* key, const QString& value) {
  QMutexLocker lock(&mutex_);
  QSettings ini(path_, QSettings::IniFormat);
  ini.setValue(key, value);
  ini.sync();
}

}  // namespace chobi
