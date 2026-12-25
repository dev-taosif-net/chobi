// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Awake.h"

#include <algorithm>

namespace chobi::core {

Awake awakeNeeded(const PlaybackState& state, const std::vector<Track>& tracks) {
  if (!state.loaded || state.paused || state.eofReached) return Awake::No;
  const auto plays = [&tracks](TrackType type) {
    // An album cover is a video track too, but nobody watches it.
    return std::any_of(tracks.begin(), tracks.end(), [type](const Track& t) {
      return t.type == type && t.selected && !t.albumArt;
    });
  };
  // While a file opens, no track is known or selected yet; it is most likely a video.
  const bool soundOnly = plays(TrackType::Audio) && !plays(TrackType::Video);
  return soundOnly ? Awake::System : Awake::Display;
}

}  // namespace chobi::core
