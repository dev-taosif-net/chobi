// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace chobi::core {

struct Chapter {
  double start = 0;   // seconds
  std::string title;  // may be empty
};

// All of these expect the chapters in order of time. Playback shows whole frames and seeks go by
// the millisecond, so a chapter counts as reached a moment before its exact start.

// The chapter playing at this time. None: there are no chapters, or the first one starts later.
std::optional<std::size_t> chapterAt(const std::vector<Chapter>& chapters, double seconds);
// The first one that starts after this time, none within the last chapter.
std::optional<std::size_t> chapterAfter(const std::vector<Chapter>& chapters, double seconds);
// The last one that starts earlier than chapter `index` does.
std::optional<std::size_t> chapterBefore(const std::vector<Chapter>& chapters, std::size_t index);

// The title on one line, or "Chapter 3" for one without a title.
std::string chapterName(const std::vector<Chapter>& chapters, std::size_t index);

}  // namespace chobi::core
