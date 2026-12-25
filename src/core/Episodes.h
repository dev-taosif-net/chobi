// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chobi::core {

// Order people expect in a folder: "Ep 2" before "Ep 10", case ignored, Bangla digits are numbers
// too ("পর্ব ২" before "পর্ব ১০"). Never calls two different names equal.
bool naturalLess(std::string_view a, std::string_view b);

// The videos among a folder's entries in natural order, always with `current` itself (even if it
// has an unusual extension or was deleted meanwhile).
struct FolderVideos {
  std::vector<std::string> names;
  std::size_t current = 0;  // index into names
};
FolderVideos sortFolderVideos(std::string_view current, const std::vector<std::string>& entries);

// What a file name says about the episode it holds.
struct EpisodeInfo {
  std::string series;  // lowercase, words separated by one space; "" when the name has none
  int season = -1;     // -1: not in the name
  int first = 0;
  int last = 0;  // differs from first in a file with several episodes (S01E03-E04)
  int year = 0;  // only for "Show - 03", the form that numbered films use too; 0: not in the name
};

// Reads S01E03, 1x03, "Season 1 Episode 3", "Ep 3", E03, "পর্ব ৩", "Show - 03" and "Show [03]".
// Deliberately not "Rocky 2", "Part 2" or a bare "03": films are named like that.
std::optional<EpisodeInfo> parseEpisode(std::string_view fileName);

// The entry that continues `current`: same series and the very next episode, or the start of the
// next season when this one has no later episode. Nothing when an episode is missing in between.
// Of several copies, the one named most like `current` (same resolution, same release).
std::optional<std::string> findNextEpisode(std::string_view current,
                                           const std::vector<std::string>& entries);

}  // namespace chobi::core
