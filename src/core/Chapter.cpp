// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Chapter.h"

#include <algorithm>

#include "core/Text.h"

namespace chobi::core {
namespace {

constexpr double kTolerance = 0.05;  // seconds, about a frame

// The first chapter that starts more than the tolerance after this time.
std::size_t firstAfter(const std::vector<Chapter>& chapters, double seconds) {
  const auto it = std::upper_bound(chapters.begin(), chapters.end(), seconds + kTolerance,
                                   [](double t, const Chapter& c) { return t < c.start; });
  return static_cast<std::size_t>(it - chapters.begin());
}

}  // namespace

std::optional<std::size_t> chapterAt(const std::vector<Chapter>& chapters, double seconds) {
  const std::size_t after = firstAfter(chapters, seconds);
  if (after == 0) return std::nullopt;
  return after - 1;
}

std::optional<std::size_t> chapterAfter(const std::vector<Chapter>& chapters, double seconds) {
  const std::size_t after = firstAfter(chapters, seconds);
  if (after == chapters.size()) return std::nullopt;
  return after;
}

std::optional<std::size_t> chapterBefore(const std::vector<Chapter>& chapters, std::size_t index) {
  // Files do have several chapters at one time. Going back must get past them.
  for (std::size_t i = index; i-- > 0;) {
    if (chapters[i].start < chapters[index].start - kTolerance) return i;
  }
  return std::nullopt;
}

std::string chapterName(const std::vector<Chapter>& chapters, std::size_t index) {
  std::string name;
  for (const char c : chapters[index].title) {
    const auto byte = static_cast<unsigned char>(c);
    if (byte > 0x20 && byte != 0x7f) {
      name += c;
    } else if (!name.empty() && name.back() != ' ') {
      name += ' ';
    }
  }
  if (!name.empty() && name.back() == ' ') name.pop_back();
  return name.empty() ? tr("Chapter %1", {std::to_string(index + 1)}) : name;
}

}  // namespace chobi::core
