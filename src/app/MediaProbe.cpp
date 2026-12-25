// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/MediaProbe.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include "app/MediaPath.h"
#include "app/ResumeService.h"
#include "core/MediaFormats.h"
#include "core/ResumeStore.h"

namespace chobi {
namespace {

// The files in `dir` whose extension `accepts`. Looks at the name first: QDir's name filters run one
// regular expression per extension on every file, which takes long in a folder of thousands.
std::vector<std::string> listFiles(const QDir& dir, bool (*accepts)(std::string_view)) {
  std::vector<std::string> entries;
  QDirIterator it(dir.path(), QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
  while (it.hasNext()) {
    it.next();
    const QString name = it.fileName();
    if (accepts(lowerSuffix(name).toStdString()) && it.fileInfo().isFile()) {
      entries.push_back(name.toStdString());
    }
  }
  return entries;
}

}  // namespace

ProbeResult probeMedia(const QString& path, const std::vector<std::string>& preferredLanguages,
                       ResumeService* resume) {
  ProbeResult result;
  result.path = path;

  const QFileInfo info(path);
  if (!info.exists()) {
    result.error = QStringLiteral("File not found.");
    return result;
  }
  if (info.isDir()) {
    result.error = QStringLiteral("This is a folder, not a video file.");
    return result;
  }
  result.exists = true;

  const QString fileName = info.fileName();
  result.resumeKey = core::ResumeStore::makeKey(fileName.toStdString(),
                                                static_cast<std::uint64_t>(info.size()));
  if (resume) result.resumePosition = resume->lookup(result.resumeKey);

  const QDir dir = info.absoluteDir();
  const std::vector<std::string> entries = listFiles(dir, core::isAutoSubtitleExtension);

  core::SubtitleMatchOptions options;
  options.preferredLanguages = preferredLanguages;
  for (core::SubtitleCandidate& c : core::findSubtitles(fileName.toStdString(), entries, options)) {
    const QString subPath = dir.filePath(QString::fromStdString(c.fileName));
    if (!QFileInfo(subPath).isReadable()) continue;
    result.subtitles.push_back({subPath, std::move(c)});
  }
  return result;
}

FolderListing listFolder(const QString& path) {
  const QFileInfo info(path);
  const std::string current = info.fileName().toStdString();
  const std::vector<std::string> entries = listFiles(info.absoluteDir(), core::isVideoExtension);
  return {core::sortFolderVideos(current, entries), core::findNextEpisode(current, entries)};
}

}  // namespace chobi
