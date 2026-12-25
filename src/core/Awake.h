// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "core/IPlayerEngine.h"
#include "core/Track.h"

namespace chobi::core {

// What the computer has to keep on while nobody touches it.
enum class Awake {
  No,
  System,   // no sleep, but the display may turn off
  Display,  // display on, which also means no sleep
};

// A playing video needs the display, playing sound only the computer. Paused, at its end or
// without a file, the computer may do what it always does.
Awake awakeNeeded(const PlaybackState& state, const std::vector<Track>& tracks);

}  // namespace chobi::core
