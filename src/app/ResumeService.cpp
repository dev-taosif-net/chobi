// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ResumeService.h"

#include <utility>
#include <vector>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutexLocker>
#include <QSaveFile>

#include "app/MediaPath.h"
#include "core/MediaFormats.h"

namespace chobi {
namespace {

constexpr qint64 kFingerprintPart = 64 * 1024;  // from each end of the file

struct FoundFile {
  std::string key;
  QString path;
  std::uint64_t size;
};

std::vector<FoundFile> videosIn(const QString& folder) {
  std::vector<FoundFile> out;
  QDirIterator it(folder, QDir::Files);
  while (it.hasNext()) {
    it.next();
    const QString name = it.fileName();
    if (!core::isVideoExtension(lowerSuffix(name).toStdString())) continue;
    const auto size = static_cast<std::uint64_t>(it.fileInfo().size());
    out.push_back({core::ResumeStore::makeKey(name.toStdString(), size), it.filePath(), size});
  }
  return out;
}

}  // namespace

std::string ResumeService::fingerprintOf(const QString& path) {
  QFile file(path);
  const qint64 size = file.size();
  if (size < kFingerprintPart || !file.open(QIODevice::ReadOnly)) return {};
  QCryptographicHash hash(QCryptographicHash::Sha1);
  const auto add = [&](qint64 from) {
    const QByteArray part = file.seek(from) ? file.read(kFingerprintPart) : QByteArray();
    hash.addData(part);
    return part.size() == kFingerprintPart;
  };
  // Both: the start alone is much the same in all episodes of a series.
  if (!add(0) || !add(size - kFingerprintPart)) return {};
  return std::to_string(size) + '-' + hash.result().toHex().toStdString();
}

bool ResumeService::isDeletedOrReplaced(const std::string& key, const QString& path) {
  const QFileInfo info(path);
  if (!info.isFile()) return true;
  return core::ResumeStore::makeKey(info.fileName().toStdString(),
                                    static_cast<std::uint64_t>(info.size())) != key;
}

ResumeService::ResumeService(QString filePath, Clock clock)
    : path_(std::move(filePath)), clock_(std::move(clock)) {}

std::int64_t ResumeService::now() const {
  return clock_ ? clock_() : QDateTime::currentSecsSinceEpoch();
}

void ResumeService::ensureLoadedLocked() {
  if (loaded_) return;
  loaded_ = true;
  QFile file(path_);
  if (file.open(QIODevice::ReadOnly)) {
    const QByteArray data = file.read(4 * 1024 * 1024);  // the store is capped far below this
    store_.parse(std::string_view(data.constData(), static_cast<std::size_t>(data.size())),
                 now());
  }
}

void ResumeService::pruneExpiredLocked() {
  if (store_.pruneExpired(now())) writeLocked();
}

std::optional<double> ResumeService::lookup(const std::string& key) {
  QMutexLocker lock(&mutex_);
  ensureLoadedLocked();
  pruneExpiredLocked();
  return store_.lookup(key, now());
}

std::optional<core::ResumeStore::Entry> ResumeService::find(const std::string& key) {
  QMutexLocker lock(&mutex_);
  ensureLoadedLocked();
  pruneExpiredLocked();
  const core::ResumeStore::Entry* entry = store_.find(key);
  return entry ? std::optional(*entry) : std::nullopt;
}

void ResumeService::record(const std::string& key, const QString& videoPath, double position,
                           double duration, const core::VideoChoices& choices) {
  // Deleted, moved or renamed while it was playing: there is no file to save a position for.
  const bool gone = !videoPath.isEmpty() && isDeletedOrReplaced(key, videoPath);
  const bool remember = core::ResumeStore::shouldRemember(position, duration) || !choices.empty();

  QMutexLocker lock(&mutex_);
  ensureLoadedLocked();
  pruneExpiredLocked();
  const core::ResumeStore::Entry* entry = store_.find(key);
  if (gone) {
    if (entry) {
      store_.detach(key);
      writeLocked();
    }
    return;
  }
  if (!entry && !remember) return;  // nothing to do
  std::string fingerprint;
  if (remember && (!entry || entry->fingerprint.empty())) {
    lock.unlock();  // a slow drive must not block a lookup
    fingerprint = fingerprintOf(videoPath);
    lock.relock();
  }
  store_.record(key, videoPath.toStdString(), position, duration, now(), fingerprint, choices);
  writeLocked();
}

std::optional<core::ResumeStore::Entry> ResumeService::adopt(const std::string& key,
                                                             const QString& path) {
  std::vector<core::ResumeStore::Entry> candidates;
  {
    QMutexLocker lock(&mutex_);
    ensureLoadedLocked();
    pruneExpiredLocked();
    candidates = store_.withSize(static_cast<std::uint64_t>(QFileInfo(path).size()));
  }
  if (candidates.empty()) return std::nullopt;
  const std::string fingerprint = fingerprintOf(path);
  for (const core::ResumeStore::Entry& e : candidates) {
    if (e.fingerprint != fingerprint || e.key == key) continue;
    if (!e.path.empty() && !isDeletedOrReplaced(e.key, QString::fromStdString(e.path))) {
      return e;  // a copy, and both may be watched
    }
    QMutexLocker lock(&mutex_);
    store_.rename(e.key, key, path.toStdString());
    writeLocked();
    return e;
  }
  return std::nullopt;
}

void ResumeService::forget(const std::string& key) {
  QMutexLocker lock(&mutex_);
  ensureLoadedLocked();
  store_.remove(key);
  writeLocked();
}

std::vector<core::ResumeStore::Entry> ResumeService::unfinished() {
  QMutexLocker lock(&mutex_);
  ensureLoadedLocked();
  return store_.unfinished(now());
}

void ResumeService::clear() {
  QMutexLocker lock(&mutex_);
  loaded_ = true;  // nothing on disk is worth reading any more
  store_ = core::ResumeStore();
  writeLocked();
}

int ResumeService::pruneDeletedVideos() {
  std::vector<core::ResumeStore::Entry> candidates;
  {
    QMutexLocker lock(&mutex_);
    ensureLoadedLocked();
    pruneExpiredLocked();
    for (const core::ResumeStore::Entry& e : store_.entries()) {
      if (!e.path.empty()) candidates.push_back(e);
    }
  }

  // Filesystem checks happen unlocked: a slow network path must not block a lookup.
  struct Change {
    std::string key;
    FoundFile now;  // no key: nowhere to be seen
  };
  std::vector<Change> changes;
  QHash<QString, bool> folders;  // asking about one on an offline share takes seconds: ask once
  QHash<QString, std::vector<FoundFile>> videos;  // in those folders that need a look
  for (const core::ResumeStore::Entry& e : candidates) {
    if (stopPruning_) break;
    const QString path = QString::fromStdString(e.path);
    const QString folder = QFileInfo(path).absolutePath();
    auto known = folders.constFind(folder);
    if (known == folders.constEnd()) known = folders.insert(folder, QFileInfo(folder).isDir());
    if (!*known) continue;  // drive/share offline
    if (!isDeletedOrReplaced(e.key, path)) continue;
    Change change{e.key, {}};
    if (!e.fingerprint.empty()) {
      auto listed = videos.constFind(folder);
      if (listed == videos.constEnd()) listed = videos.insert(folder, videosIn(folder));
      for (const FoundFile& file : *listed) {
        if (e.fingerprint.rfind(std::to_string(file.size) + '-', 0) == 0 &&
            fingerprintOf(file.path) == e.fingerprint) {
          change.now = file;
          break;
        }
      }
    }
    changes.push_back(std::move(change));
  }
  if (changes.empty()) return 0;

  QMutexLocker lock(&mutex_);
  for (const Change& c : changes) {
    // A copy with a position of its own keeps that.
    if (c.now.key.empty() || store_.find(c.now.key)) {
      store_.detach(c.key);
    } else {
      store_.rename(c.key, c.now.key, c.now.path.toStdString());
    }
  }
  writeLocked();
  return static_cast<int>(changes.size());
}

void ResumeService::writeLocked() {
  QDir().mkpath(QFileInfo(path_).absolutePath());
  QSaveFile file(path_);
  if (!file.open(QIODevice::WriteOnly)) return;
  const std::string text = store_.serialize();
  // What somebody watched is nobody else's business. (Windows: the folder is private already.)
  file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
  file.write(text.data(), static_cast<qint64>(text.size()));
  file.commit();
}

}  // namespace chobi
