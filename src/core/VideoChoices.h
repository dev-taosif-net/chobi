// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/Track.h"

namespace chobi::core {

// What the user set for one video only. It is kept with the video's position and comes back the
// next time the video opens.
struct VideoChoices {
  double subtitleDelay = 0;     // seconds
  std::int64_t audioTrack = 0;  // 0: none picked
  // See subtitleName(). "": none picked.
  std::string subtitle;
  double aspectRatio = 0;  // one of kAspectRatios
  double zoom = 1;
  int rotation = 0;    // degrees, clockwise: 0, 90, 180 or 270
  int brightness = 0;  // -100..100
  int contrast = 0;
  bool deinterlace = false;

  bool operator==(const VideoChoices& other) const;
  bool operator!=(const VideoChoices& other) const { return !(*this == other); }
  bool empty() const { return *this == VideoChoices{}; }
};

// One line of text, "" for no choices. Reading it never fails: what is unknown or out of range is
// left at its normal value.
std::string serialize(const VideoChoices& choices);
VideoChoices parseVideoChoices(std::string_view text);

// How a subtitle track is found again: one in the video by its number, a file by its name, because
// the number of that depends on what else is in the folder.
std::string subtitleName(const Track& track);
std::int64_t subtitleNamed(const std::vector<Track>& tracks, std::string_view name);  // 0: gone

}  // namespace chobi::core
