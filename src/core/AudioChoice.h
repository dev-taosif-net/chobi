// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/Track.h"

namespace chobi::core {

// Rules for the remembered audio language. `language` is always that language, "" for none.

// By title: engines don't report the containers' own commentary flag.
bool isCommentary(const Track& track);

// The language to remember when the user picks this track. "" (keep what is remembered) for a
// commentary or a track without a language: neither says which dub the user wants.
std::string languageToRemember(const Track& picked);

// The engine keeps a picked track for following files with the same track layout. That is right
// for a series (the 5.1 track, or the second of two untagged ones), but not for a commentary,
// nor when the file has a track in the remembered language and the pick is another one.
bool pickMayCarryOver(const std::vector<Track>& tracks, std::int64_t pickedId,
                      std::string_view language);

// The engine matches languages only, so it may start a file with a commentary because of the
// remembered language. Returns the track to play instead (same language first, else the file's
// default), or 0 when the engine's selection is fine.
std::int64_t replacementForCommentary(const std::vector<Track>& tracks, std::string_view language);

}  // namespace chobi::core
