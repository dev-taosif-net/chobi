// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <iterator>
#include <string_view>

namespace chobi::core {

// How subtitles without a style of their own look. The names go into the settings file.
struct SubtitleColor {
  const char* key;
  const char* name;   // for core::tr()
  const char* value;  // #RRGGBB
};
inline constexpr SubtitleColor kSubtitleColors[] = {{"white", "White", "#FFFFFF"},
                                                    {"yellow", "Yellow", "#FFE14D"},
                                                    {"green", "Green", "#7CFC9A"},
                                                    {"blue", "Light blue", "#8FD8FF"},
                                                    {"gray", "Gray", "#C0C0C0"}};

struct SubtitleBackground {
  const char* key;
  const char* name;
  const char* color;  // #AARRGGBB; "": an outline around the letters instead
};
inline constexpr SubtitleBackground kSubtitleBackgrounds[] = {{"none", "Outline", ""},
                                                              {"shade", "Shaded box", "#99000000"},
                                                              {"black", "Black box", "#FF000000"}};

inline constexpr int kMaxSubtitleLift = 80;  // percent of the picture's height
inline constexpr int kSubtitleLiftStep = 5;

struct SubtitleLook {
  std::size_t color = 0;       // index into kSubtitleColors
  std::size_t background = 0;  // and into kSubtitleBackgrounds
  int lift = 0;  // how far above their normal place, in percent of the picture's height

  bool operator==(const SubtitleLook& o) const {
    return color == o.color && background == o.background && lift == o.lift;
  }
  bool operator!=(const SubtitleLook& o) const { return !(*this == o); }
};

// The place in one of the tables above; the first, normal one for an unknown key.
template <typename T, std::size_t N>
constexpr std::size_t indexOfKey(const T (&table)[N], std::string_view key) {
  for (std::size_t i = 0; i < N; ++i) {
    if (key == table[i].key) return i;
  }
  return 0;
}

}  // namespace chobi::core
