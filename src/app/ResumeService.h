// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <QMutex>
#include <QString>

#include "core/ResumeStore.h"

namespace chobi {

// Thread-safe, file-backed wrapper around core::ResumeStore. Called from worker threads only,
// so the UI thread never touches the resume file. Saved positions are removed when they are
// older than 7 days (core::ResumeStore::kRetentionSeconds). A video that was renamed or moved is
// recognized by its fingerprint.
class ResumeService {
 public:
  using Clock = std::function<std::int64_t()>;  // Unix seconds; injectable for tests

  explicit ResumeService(QString filePath, Clock clock = {});

  std::optional<double> lookup(const std::string& key);
  // Everything kept about a video, whether or not there is a position (then it is 0).
  std::optional<core::ResumeStore::Entry> find(const std::string& key);
  // For a video nothing is known about: what was kept when it had another name, which is its own
  // from now on (or a copy of it, if that file is still there). Reads a little of the video if
  // there is one of the same size to compare it with.
  std::optional<core::ResumeStore::Entry> adopt(const std::string& key, const QString& path);
  void record(const std::string& key, const QString& videoPath, double position, double duration,
              const core::VideoChoices& choices = {});
  void forget(const std::string& key);
  void clear();  // forget every saved position
  // See core::ResumeStore::unfinished(). Doesn't look whether the files are there.
  std::vector<core::ResumeStore::Entry> unfinished();
  // Whether the file at `path` is gone or is no longer the one the key was made for.
  static bool isDeletedOrReplaced(const std::string& key, const QString& path);

  // The size and a hash of the first and last part, "" if it is too small to tell files apart.
  static std::string fingerprintOf(const QString& path);

  // Looks after positions whose video file is gone or was replaced by a different file. If the file
  // only has another name in the same folder, the position goes along; else only the fingerprint
  // stays, or nothing without one. Entries
  // whose whole folder is missing (unplugged drive, offline share) are kept; the 7-day expiry
  // removes them if they never come back. Stats files without holding the lock. Returns the
  // number of entries changed.
  int pruneDeletedVideos();
  void stopPruning() { stopPruning_ = true; }  // thread-safe; quitting shouldn't wait for it

 private:
  std::int64_t now() const;
  void ensureLoadedLocked();
  void pruneExpiredLocked();
  void writeLocked();

  QMutex mutex_;
  QString path_;
  Clock clock_;
  core::ResumeStore store_;
  bool loaded_ = false;
  std::atomic<bool> stopPruning_{false};
};

}  // namespace chobi
