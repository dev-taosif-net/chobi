// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/SubtitleFinder.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <tuple>
#include <utility>

#include "core/Language.h"
#include "core/MediaFormats.h"

namespace chobi::core {
namespace {

constexpr std::size_t kMaxTagTokens = 3;

// Say which kind of a language: "Brazilian Portuguese.srt", "Simplified.chi.srt".
constexpr std::string_view kVariants[] = {"american", "brazilian", "canadian",    "castilian",
                                          "european", "latin",     "simplified",  "traditional"};

bool equalsIgnoreAsciiCase(std::string_view a, std::string_view b) {
  return a.size() == b.size() && toLowerAscii(a) == toLowerAscii(b);
}

int formatRank(std::string_view format) {
  if (format == "ass") return 0;
  if (format == "ssa") return 1;
  if (format == "srt") return 2;
  return 3;  // vtt
}

// Parses "en.forced" / "sdh.en-US" style tag lists. Rejects unknown tokens.
bool parseTags(std::string_view tags, SubtitleCandidate* c) {
  std::size_t count = 0;
  bool haveLanguage = false;
  while (true) {
    const std::size_t dot = tags.find('.');
    const std::string_view token = tags.substr(0, dot);
    if (token.empty() || ++count > kMaxTagTokens) return false;

    const std::string lower = toLowerAscii(token);
    if (lower == "forced") {
      c->forced = true;
    } else if (lower == "sdh" || lower == "cc") {
      c->hearingImpaired = true;
    } else if (lower == "default" || lower == "full") {
      // Informational flags; accepted but not ranked.
    } else {
      LanguageTag tag;
      if (haveLanguage || !parseLanguageTag(token, &tag)) return false;
      haveLanguage = true;
      c->language = tag.primary;
      c->languageTag = tag.full;
    }

    if (dot == std::string_view::npos) return true;
    tags.remove_prefix(dot + 1);
  }
}

// The name in front of a subtitle extension; also fills in the names and the format.
std::optional<std::string_view> subtitleStem(std::string_view entry, SubtitleCandidate* c) {
  const std::size_t dot = entry.rfind('.');
  if (dot == std::string_view::npos || dot == 0) return std::nullopt;
  const std::string format = toLowerAscii(entry.substr(dot + 1));
  if (!isAutoSubtitleExtension(format)) return std::nullopt;

  c->fileName = std::string(entry);
  c->title = c->fileName;
  c->format = format;
  return entry.substr(0, dot);
}

bool isDigits(std::string_view s) {
  return s.find_first_not_of("0123456789") == std::string_view::npos;
}

struct Words {
  std::vector<std::string> extras;  // what isn't the language itself, for the title
  bool hi = false;                  // Hindi if no other language comes, otherwise hearing-impaired
};

// One word of a name like "3_English (SDH)".
bool parseWord(std::string_view word, SubtitleCandidate* c, Words* words) {
  const std::string lower = toLowerAscii(word);
  if (lower == "hi" && c->language.empty()) {
    words->hi = true;
    return true;
  }
  if (lower == "forced") {
    c->forced = true;
  } else if (lower == "sdh" || lower == "cc" || lower == "hi") {
    if (std::exchange(c->hearingImpaired, true)) return true;  // "SDH.eng.HI": once is enough
  } else if (lower == "default" || lower == "full") {
    return true;
  } else if (std::find(std::begin(kVariants), std::end(kVariants), lower) == std::end(kVariants) &&
             !(isDigits(word) && word.size() <= 2)) {  // "English (2)"
    LanguageTag tag;
    if (!parseLanguageTag(word, &tag)) return false;
    if (!c->language.empty() && c->language != tag.primary) return false;
    if (c->languageTag.size() < tag.full.size()) c->languageTag = tag.full;
    c->language = tag.primary;
    return true;
  }
  words->extras.emplace_back(word);
  return true;
}

// Calls `f` for each part between the separators until it returns false.
template <typename F>
bool everyPart(std::string_view s, const char* separators, F f) {
  while (true) {
    const std::size_t begin = s.find_first_not_of(separators);
    if (begin == std::string_view::npos) return true;
    s.remove_prefix(begin);
    const std::size_t end = std::min(s.find_first_of(separators), s.size());
    if (!f(s.substr(0, end))) return false;
    s.remove_prefix(end);
  }
}

// "2_English.srt": a file named by its language alone.
std::optional<SubtitleCandidate> matchLanguageName(std::string_view entry) {
  SubtitleCandidate c;
  const std::optional<std::string_view> stem = subtitleStem(entry, &c);
  if (!stem) return std::nullopt;

  std::string_view name = *stem;
  const std::size_t digits = std::min(name.find_first_not_of("0123456789"), name.size());
  if (digits > 0 && digits <= 3) {
    for (char digit : name.substr(0, digits)) c.number = c.number * 10 + (digit - '0');
    name.remove_prefix(digits);
  }
  Words words;
  const bool understood = everyPart(name, " .,()[]", [&](std::string_view part) {
    // "en-US" is one word, "English_SDH" is two.
    if (parseLanguageTag(part, nullptr)) return parseWord(part, &c, &words);
    return everyPart(part, "-_", [&](std::string_view w) { return parseWord(w, &c, &words); });
  });
  if (!understood) return std::nullopt;
  if (words.hi && (c.language.empty() || c.language == "hi")) {
    c.language = "hi";
    if (c.languageTag.empty()) c.languageTag = "hi";
  } else if (words.hi && !std::exchange(c.hearingImpaired, true)) {
    words.extras.emplace_back("HI");
  }
  if (c.language.empty()) return std::nullopt;

  c.title.clear();
  for (const std::string& extra : words.extras) c.title += (c.title.empty() ? "" : " ") + extra;
  if (c.title.empty()) c.title = languageDisplayName(c.languageTag);
  return c;
}

std::optional<SubtitleCandidate> matchEntry(std::string_view videoStem, std::string_view entry) {
  SubtitleCandidate c;
  const std::optional<std::string_view> found = subtitleStem(entry, &c);
  if (!found) return std::nullopt;
  const std::string_view stem = *found;
  if (stem.size() < videoStem.size()) return std::nullopt;

  const std::string_view head = stem.substr(0, videoStem.size());
  if (head == videoStem) {
    c.exactCase = true;
  } else if (equalsIgnoreAsciiCase(head, videoStem)) {
    c.exactCase = false;
  } else {
    return std::nullopt;
  }

  const std::string_view rest = stem.substr(videoStem.size());
  if (rest.empty()) return c;
  if (rest.front() != '.') return std::nullopt;  // "Movie2.srt", "Movie Part2.srt"
  if (!parseTags(rest.substr(1), &c)) return std::nullopt;
  return c;
}

}  // namespace

std::string_view fileStem(std::string_view fileName) {
  const std::size_t dot = fileName.rfind('.');
  if (dot == std::string_view::npos || dot == 0) return fileName;
  return fileName.substr(0, dot);
}

bool isSubtitleFolderName(std::string_view name) {
  return equalsIgnoreAsciiCase(name, "subs") || equalsIgnoreAsciiCase(name, "subtitles") ||
         equalsIgnoreAsciiCase(name, "sub");
}

bool isFolderOfVideo(std::string_view videoFileName, std::string_view folderName) {
  return !folderName.empty() && (equalsIgnoreAsciiCase(folderName, fileStem(videoFileName)) ||
                                 equalsIgnoreAsciiCase(folderName, videoFileName));
}

std::vector<SubtitleCandidate> findSubtitles(std::string_view videoFileName,
                                             const std::vector<std::string>& directoryEntries,
                                             const SubtitleMatchOptions& options,
                                             const std::vector<SubtitleFolder>& folders) {
  const std::string_view videoStem = fileStem(videoFileName);
  std::vector<SubtitleCandidate> found;
  if (videoStem.empty()) return found;

  const auto matchByName = [&](const std::string& entry) {
    auto c = matchEntry(videoStem, entry);
    if (!c && videoStem != videoFileName) c = matchEntry(videoFileName, entry);  // Movie.mkv.srt
    return c;
  };
  for (const std::string& entry : directoryEntries) {
    if (entry == videoFileName) continue;
    if (auto c = matchByName(entry)) found.push_back(std::move(*c));
  }
  for (const SubtitleFolder& folder : folders) {
    for (const std::string& entry : folder.entries) {
      auto c = matchByName(entry);
      if (!c && folder.forThisVideo) c = matchLanguageName(entry);
      if (!c) continue;
      c->folder = folder.path;
      found.push_back(std::move(*c));
    }
  }

  const auto& prefs = options.preferredLanguages;
  auto languageRank = [&prefs](const SubtitleCandidate& c) -> std::size_t {
    if (c.language.empty()) return prefs.size();  // untagged
    const auto it = std::find(prefs.begin(), prefs.end(), c.language);
    return it != prefs.end() ? static_cast<std::size_t>(it - prefs.begin()) : prefs.size() + 1;
  };
  auto key = [&](const SubtitleCandidate& c) {
    return std::make_tuple(languageRank(c), c.language, c.forced, !c.folder.empty(), c.languageTag,
                           c.hearingImpaired, !c.exactCase, formatRank(c.format), c.number,
                           c.fileName, c.folder);
  };
  std::sort(found.begin(), found.end(),
            [&](const SubtitleCandidate& a, const SubtitleCandidate& b) { return key(a) < key(b); });
  return found;
}

}  // namespace chobi::core
