// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "core/Track.h"

namespace chobi::core {

// The track to show along with the selected subtitles, for a user who wants a second one in this
// language (a core::languageKey). 0 if there is none, or if the selected one is in it already.
std::int64_t secondSubtitle(const std::vector<Track>& tracks, std::string_view language);

}  // namespace chobi::core
