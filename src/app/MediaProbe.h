// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <vector>

#include <QString>
#include <QStringList>

#include "core/Episodes.h"
#include "core/SubtitleFinder.h"
#include "core/VideoChoices.h"

namespace chobi {

class ResumeService;

struct ExternalSubtitle {
  QString path;  // to open; maybe a copy, see BijoySubtitles.h
  core::SubtitleCandidate info;
};

struct ProbeResult {
  QString path;
  bool exists = false;
  QString error;
  std::string resumeKey;
  std::optional<double> resumePosition;
  core::VideoChoices choices;  // what was set for it the last time
  bool isFolder = false;       // then `videos` is all there is
  std::vector<std::string> videos;
  std::vector<ExternalSubtitle> subtitles;  // best first
};

// Everything that touches the filesystem before playback: stat, the names in the video's folder, in
// a "Subs" folder there and in the one inside that has the video's name, and the resume lookup.
// Never goes deeper, and looks only at the files it chose. Runs on a worker thread.
ProbeResult probeMedia(const QString& path, const std::vector<std::string>& preferredLanguages,
                       ResumeService* resume);

struct FolderListing {
  core::FolderVideos videos;
  std::optional<std::string> nextEpisode;
};

// The videos among these files and folders, in the folders at any depth, each once and in the order
// people expect. Addresses go last. Runs on a worker thread.
std::vector<std::string> collectVideos(const QStringList& locations);

// The other videos in the folder of `path`, one non-recursive listing. Runs on a worker thread.
FolderListing listFolder(const QString& path);

}  // namespace chobi
