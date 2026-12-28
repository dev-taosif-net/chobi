// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace chobi::core {

// Bangla from before Unicode: text for the Bijoy fonts (SutonnyMJ and the other "...MJ" ones),
// which draw Bangla letters in place of Latin ones. In any other font "Avgvi" stays "Avgvi" instead
// of "আমার". Many older Bangla subtitles are like this.

// Every letter of `text` (UTF-8) is taken for Bijoy.
std::string bijoyToUnicode(std::string_view text);

// Whether text that doesn't name its font is Bijoy. Careful: other languages must never be touched.
bool looksLikeBijoy(std::string_view text);

// A whole subtitle file, as read from the disk, with its Bijoy text as Unicode; the result is
// UTF-8. Nothing if there is none in it, so the file is good as it is. Where the file names its
// fonts, only what is in a Bijoy font is converted, and `font` takes the place of that font.
enum class SubtitleKind { Srt, Vtt, Ass };
std::optional<std::string> convertBijoySubtitles(std::string_view file, SubtitleKind kind,
                                                 std::string_view font);

}  // namespace chobi::core
