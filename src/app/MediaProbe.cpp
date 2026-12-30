// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/MediaProbe.h"

#include <algorithm>
#include <functional>

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>

#include "app/BijoySubtitles.h"
#include "app/MediaPath.h"
#include "app/ResumeService.h"
#include "core/MediaFormats.h"
#include "core/PlayQueue.h"
#include "core/ResumeStore.h"
#include "core/Text.h"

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

// The names in `dir`, as they come. Doesn't look at the files behind them: on a network drive that
// can cost a round trip each.
template <typename F>
void forEachName(const QString& dir, F f) {
  QDirIterator it(dir, QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
  while (it.hasNext()) {
    it.next();
    f(it.fileName());
  }
}

bool isSubtitle(const QString& name) {
  return core::isAutoSubtitleExtension(lowerSuffix(name).toStdString());
}

// What the folders for subtitles in `dir` hold for this video: `names`, and in each the one folder
// that has the video's name. No deeper, and no folder twice: a link may lead back up.
std::vector<core::SubtitleFolder> listSubtitleFolders(const QDir& dir, const std::string& video,
                                                      QStringList names, bool onlyVideo) {
  constexpr int kMaxFolders = 4;  // Linux tells "Subs" from "subs"
  std::vector<core::SubtitleFolder> out;
  QSet<QString> seen{dir.canonicalPath()};
  const auto list = [&](const QString& path, bool forThisVideo, bool lookForOwn) {
    QStringList own;
    // Empty for what isn't there, and for a link in a circle.
    const QString real = QFileInfo(dir.filePath(path)).canonicalFilePath();
    if (real.isEmpty() || seen.contains(real)) return own;
    seen.insert(real);
    core::SubtitleFolder folder{path.toStdString(), forThisVideo, {}};
    forEachName(real, [&](const QString& name) {
      if (isSubtitle(name)) folder.entries.push_back(name.toStdString());
      if (lookForOwn && core::isFolderOfVideo(video, name.toStdString())) own << name;
    });
    out.push_back(std::move(folder));
    own.sort();
    return own.mid(0, kMaxFolders);
  };
  names.sort();
  for (const QString& name : names.mid(0, kMaxFolders)) {
    for (const QString& own : list(name, onlyVideo, true)) {
      list(name + QLatin1Char('/') + own, true, false);
    }
  }
  return out;
}

}  // namespace

ProbeResult probeMedia(const QString& path, const std::vector<std::string>& preferredLanguages,
                       ResumeService* resume) {
  ProbeResult result;
  result.path = path;

  const QFileInfo info(path);
  if (!info.exists()) {
    result.error = QString::fromStdString(core::tr("File not found."));
    return result;
  }
  if (info.isDir()) {
    result.isFolder = true;
    result.videos = collectVideos({path});
    result.exists = !result.videos.empty();
    if (!result.exists) {
      result.error = QString::fromStdString(core::tr("There are no videos in this folder."));
    }
    return result;
  }
  result.exists = true;

  const QString fileName = info.fileName();
  result.resumeKey = core::ResumeStore::makeKey(fileName.toStdString(),
                                                static_cast<std::uint64_t>(info.size()));
  if (resume) {
    std::optional<core::ResumeStore::Entry> known = resume->find(result.resumeKey);
    if (!known) known = resume->adopt(result.resumeKey, path);
    if (known) {
      if (known->position > 0) result.resumePosition = known->position;
      result.choices = known->choices;
    }
  }

  const QDir dir = info.absoluteDir();
  std::vector<std::string> entries;
  QStringList subtitleFolders;
  bool onlyVideo = true;
#ifdef Q_OS_WIN
  constexpr Qt::CaseSensitivity kNameCase = Qt::CaseInsensitive;  // the path may be typed by hand
#else
  constexpr Qt::CaseSensitivity kNameCase = Qt::CaseSensitive;
#endif
  forEachName(dir.path(), [&](const QString& name) {
    if (isSubtitle(name)) {
      entries.push_back(name.toStdString());
    } else if (core::isSubtitleFolderName(name.toStdString())) {
      subtitleFolders << name;
    } else if (onlyVideo && name.compare(fileName, kNameCase) != 0) {
      onlyVideo = !core::isVideoExtension(lowerSuffix(name).toStdString());
    }
  });

  core::SubtitleMatchOptions options;
  options.preferredLanguages = preferredLanguages;
  const std::vector<core::SubtitleFolder> folders =
      listSubtitleFolders(dir, fileName.toStdString(), subtitleFolders, onlyVideo);
  bool newLanguage = false;
  for (core::SubtitleCandidate& c :
       core::findSubtitles(fileName.toStdString(), entries, options, folders)) {
    const std::string name = c.folder.empty() ? c.fileName : c.folder + '/' + c.fileName;
    const QString subPath = dir.filePath(QString::fromStdString(name));
    const QFileInfo file(subPath);
    if (!file.isFile() || !file.isReadable()) continue;
    const QString copy = unicodeCopy(subPath, c.languageTag);
    if (!copy.isEmpty() && c.language.empty()) {
      c.language = c.languageTag = "bn";
      newLanguage = true;
    }
    result.subtitles.push_back({copy.isEmpty() ? subPath : copy, std::move(c)});
  }
  if (newLanguage) {  // findSubtitles() goes by this first
    const auto rank = [&](const ExternalSubtitle& s) {
      const auto it =
          std::find(preferredLanguages.begin(), preferredLanguages.end(), s.info.language);
      if (it != preferredLanguages.end()) return it - preferredLanguages.begin();
      return static_cast<std::ptrdiff_t>(preferredLanguages.size()) + !s.info.language.empty();
    };
    std::stable_sort(result.subtitles.begin(), result.subtitles.end(),
                     [&](const auto& a, const auto& b) { return rank(a) < rank(b); });
  }
  return result;
}

std::vector<std::string> collectVideos(const QStringList& locations) {
  constexpr int kMaxDepth = 6;
  std::vector<std::string> files, addresses;
  QSet<QString> seen;  // links may lead back up, and a folder may be dropped along with its files
  const auto add = [&](const QString& path) {
    if (seen.contains(path) || files.size() >= core::PlayQueue::kCapacity) return;
    seen.insert(path);
    files.push_back(path.toStdString());
  };
  const std::function<void(const QString&, int)> addFolder = [&](const QString& path, int depth) {
    const QString real = QFileInfo(path).canonicalFilePath();
    if (real.isEmpty() || seen.contains(real) || files.size() >= core::PlayQueue::kCapacity) return;
    seen.insert(real);
    QStringList folders;
    QDirIterator it(path, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);  // not hidden ones
    while (it.hasNext()) {
      it.next();
      // Hidden, also where only an attribute counts: macOS leaves a "._Film.mkv" for each film.
      if (it.fileName().startsWith(QLatin1Char('.'))) continue;
      if (it.fileInfo().isDir()) {
        folders << it.filePath();
      } else if (core::isVideoExtension(lowerSuffix(it.fileName()).toStdString())) {
        add(it.filePath());
      }
    }
    if (depth >= kMaxDepth) return;
    folders.sort();
    for (const QString& folder : folders) addFolder(folder, depth + 1);
  };
  for (const QString& location : locations) {
    const std::optional<MediaSource> source = mediaSourceFromArgument(location);
    if (!source) continue;
    if (!source->isLocalFile) {
      addresses.push_back(source->location.toStdString());
    } else if (QFileInfo(source->location).isDir()) {
      addFolder(source->location, 0);
    } else if (core::isVideoExtension(lowerSuffix(source->location).toStdString())) {
      add(source->location);
    }
  }
  std::sort(files.begin(), files.end(), core::naturalPathLess);
  files.insert(files.end(), addresses.begin(), addresses.end());
  return files;
}

FolderListing listFolder(const QString& path) {
  const QFileInfo info(path);
  const std::string current = info.fileName().toStdString();
  const std::vector<std::string> entries = listFiles(info.absoluteDir(), core::isVideoExtension);
  return {core::sortFolderVideos(current, entries), core::findNextEpisode(current, entries)};
}

}  // namespace chobi
