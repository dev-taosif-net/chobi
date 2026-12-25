// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace chobi::core {

struct LanguageTag {
  std::string primary;  // ISO 639-1 code, lowercase ("en", "bn")
  std::string full;     // normalized tag with region/script ("en-US", "zh-Hans")
};

// Parses a filename token or metadata value as a language. Accepts ISO 639-1 ("en"),
// ISO 639-2 ("eng", "ben"), common English names ("english", "bangla") and region/script
// subtags ("en-US", "pt_BR", "zh-Hans"). Returns false for anything else, including "und".
bool parseLanguageTag(std::string_view token, LanguageTag* out);

// Convenience wrapper: normalized primary code, or "" when not a recognized language.
std::string normalizeLanguage(std::string_view token);

// Track metadata only: true for "" and the ISO 639-2 placeholders that name no language ("und").
bool isUnknownLanguage(std::string_view code);

// One spelling for each language, to store and compare: "hin" -> "hi", "ben" -> "bn", "hin-IN" ->
// "hi-IN". Three-letter codes this file doesn't list ("bho") stay as they are. "" if unknown.
std::string languageKey(std::string_view tag);

// Same language in any spelling, whatever the region; never true for unknown languages.
bool sameLanguage(std::string_view a, std::string_view b);

// `key` (from languageKey) followed by the ISO 639-2 codes of its language, for engines that
// don't treat all of them alike: "tl" -> "tl", "fil", "tgl".
std::vector<std::string> languageCodes(std::string_view key);

// Human-readable English name ("bn" -> "Bangla"). Unknown codes are returned uppercased.
std::string languageDisplayName(std::string_view code);

std::string toLowerAscii(std::string_view s);

}  // namespace chobi::core
