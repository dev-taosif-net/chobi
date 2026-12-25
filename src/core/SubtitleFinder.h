// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace chobi::core {

struct SubtitleCandidate {
  std::string fileName;     // directory entry name (UTF-8)
  std::string folder;       // SubtitleFolder::path, "" next to the video
  std::string title;        // for the menu: the file name, or "SDH" of "3_English (SDH).srt"
  std::string language;     // ISO 639-1 primary code, "" when the file has no language tag
  std::string languageTag;  // normalized full tag ("en-US"), "" when untagged
  std::string format;       // "ass", "ssa", "srt" or "vtt"
  bool forced = false;
  bool hearingImpaired = false;  // ".sdh" / ".cc"
  bool exactCase = true;         // stem matched without case folding
  int number = 0;                // of "2_English.srt"
};

struct SubtitleMatchOptions {
  // ISO 639-1 codes, most preferred first (e.g. {"bn", "en"}).
  std::vector<std::string> preferredLanguages;
};

// A folder for subtitles next to the video ("Subs"), or one in there for each video
// ("Subs/Show.S01E01.720p").
struct SubtitleFolder {
  std::string path;  // from the video's folder, with '/'
  // Whatever is in here is for this video: the folder has its name, or there is no other video.
  // Only then may a file have no more than a language for a name.
  bool forThisVideo = false;
  std::vector<std::string> entries;
};

// "Subs", "Subtitles" or "Sub", in any letter case.
bool isSubtitleFolderName(std::string_view name);

// Whether a folder inside such a folder is named after the video, with or without its extension.
bool isFolderOfVideo(std::string_view videoFileName, std::string_view folderName);

// Picks the external subtitle files that belong to `videoFileName` from `directoryEntries`, the
// video's own folder, and from `folders`, and returns them best-first. A file matches when its name
// is the video's stem followed by optional dot-separated language/flag tokens and a subtitle
// extension:
//   Movie.mkv -> Movie.srt, Movie.en.srt, Movie.en-US.srt, Movie.bn.forced.ass
// In a folder that is for this video alone, its name may also be just a language, with a number in
// front and flags or a variant around it:
//   English.srt, 2_English.srt, bn.srt, SDH.eng.HI.srt, Brazilian Portuguese.srt
// Anything else (Movie2.srt, Movie.Part2.srt, Other.srt) is rejected.
//
// Ordering is deterministic: preferred languages (in order), then untagged files, then other
// languages alphabetically; within a language, non-forced before forced, next to the video before
// a subtitle folder, no region before regions, regular before SDH, exact-case before case-folded,
// ASS > SSA > SRT > VTT, and finally by number and name.
std::vector<SubtitleCandidate> findSubtitles(std::string_view videoFileName,
                                             const std::vector<std::string>& directoryEntries,
                                             const SubtitleMatchOptions& options,
                                             const std::vector<SubtitleFolder>& folders = {});

// File name without its last extension ("a.b.mkv" -> "a.b").
std::string_view fileStem(std::string_view fileName);

}  // namespace chobi::core
