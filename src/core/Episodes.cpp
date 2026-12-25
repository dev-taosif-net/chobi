// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Episodes.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>

#include "core/Language.h"
#include "core/MediaFormats.h"
#include "core/SubtitleFinder.h"

namespace chobi::core {
namespace {

// --- Characters -------------------------------------------------------------------------------

// Takes the next character off `s`. A byte that is not valid UTF-8 counts as one character.
char32_t takeChar(std::string_view* s) {
  const auto byte = [s](std::size_t i) { return static_cast<unsigned char>((*s)[i]); };
  const unsigned char lead = byte(0);
  const std::size_t size = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
  char32_t c = lead;
  if (size > 1 && size <= s->size()) {
    c = lead & (0xFF >> (size + 1));
    for (std::size_t i = 1; i < size; ++i) {
      if ((byte(i) & 0xC0) != 0x80) {
        s->remove_prefix(1);
        return lead;
      }
      c = (c << 6) | (byte(i) & 0x3F);
    }
    s->remove_prefix(size);
    return c;
  }
  s->remove_prefix(1);
  return c;
}

void appendUtf8(std::string* out, char32_t c) {
  if (c < 0x80) {
    out->push_back(static_cast<char>(c));
  } else if (c < 0x800) {
    out->push_back(static_cast<char>(0xC0 | (c >> 6)));
    out->push_back(static_cast<char>(0x80 | (c & 0x3F)));
  } else if (c < 0x10000) {
    out->push_back(static_cast<char>(0xE0 | (c >> 12)));
    out->push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | (c & 0x3F)));
  } else {
    out->push_back(static_cast<char>(0xF0 | (c >> 18)));
    out->push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | (c & 0x3F)));
  }
}

// Lowercase for the scripts whose capitals are a fixed distance away; Bangla digits as 0-9.
char32_t fold(char32_t c) {
  if (c >= U'A' && c <= U'Z') return c + 0x20;
  if (c >= 0x09E6 && c <= 0x09EF) return U'0' + (c - 0x09E6);
  if (c >= 0x00C0 && c <= 0x00DE && c != 0x00D7) return c + 0x20;  // Latin-1
  if (c >= 0x0391 && c <= 0x03A9) return c + 0x20;                 // Greek
  if (c >= 0x0410 && c <= 0x042F) return c + 0x20;                 // Cyrillic
  if (c >= 0x0400 && c <= 0x040F) return c + 0x50;
  return c;
}

std::u32string foldAll(std::string_view s) {
  std::u32string out;
  out.reserve(s.size());
  while (!s.empty()) out.push_back(fold(takeChar(&s)));
  return out;
}

bool isDigit(char32_t c) { return c >= U'0' && c <= U'9'; }

// --- Natural order ----------------------------------------------------------------------------

// <0, 0 or >0. Digit runs compare by value, whatever their length or leading zeros.
int compareNatural(const std::u32string& a, const std::u32string& b) {
  std::size_t i = 0, j = 0;
  while (i < a.size() && j < b.size()) {
    if (isDigit(a[i]) && isDigit(b[j])) {
      while (i < a.size() && a[i] == U'0') ++i;
      while (j < b.size() && b[j] == U'0') ++j;
      std::size_t endA = i, endB = j;
      while (endA < a.size() && isDigit(a[endA])) ++endA;
      while (endB < b.size() && isDigit(b[endB])) ++endB;
      if (endA - i != endB - j) return endA - i < endB - j ? -1 : 1;
      for (; i < endA; ++i, ++j) {
        if (a[i] != b[j]) return a[i] < b[j] ? -1 : 1;
      }
    } else {
      if (a[i] != b[j]) return a[i] < b[j] ? -1 : 1;
      ++i;
      ++j;
    }
  }
  if (i < a.size()) return 1;
  return j < b.size() ? -1 : 0;
}

bool isVideoName(std::string_view name) {
  if (name.empty() || name.front() == '.') return false;  // "._Ep 1.mkv": macOS metadata
  const std::size_t dot = name.rfind('.');
  return dot != std::string_view::npos && isVideoExtension(toLowerAscii(name.substr(dot + 1)));
}

// --- Episode numbers --------------------------------------------------------------------------

// A run of letters and digits, folded.
struct Token {
  std::string gap;  // what separates it from the token before
  std::string text;
  bool tag = false;  // inside [] or {}: the release group, checksum, resolution
};

// The last token is empty and only carries what follows the last word.
std::vector<Token> tokenize(std::string_view name) {
  std::vector<Token> out(1);
  int depth = 0;
  while (!name.empty()) {
    char32_t c = fold(takeChar(&name));
    if (c == U'\'' || c == 0x2019) continue;  // "Grey's" is also written "Greys"
    if (c == 0x00A0 || c == 0x3000) c = U' ';
    if (c >= 0x2010 && c <= 0x2015) c = U'-';  // typographic dashes
    if (c == 0x3010) c = U'[';
    if (c == 0x3011) c = U']';
    if (isDigit(c) || (c >= U'a' && c <= U'z') || c >= 0x80) {
      if (out.back().text.empty()) out.back().tag = depth > 0;
      appendUtf8(&out.back().text, c);
      continue;
    }
    if (!out.back().text.empty()) out.emplace_back();
    out.back().gap.push_back(static_cast<char>(c));
    if (c == U'[' || c == U'{') ++depth;
    if ((c == U']' || c == U'}') && depth > 0) --depth;
  }
  if (!out.back().text.empty()) out.emplace_back();
  return out;
}

bool take(std::string_view* s, std::string_view prefix) {
  if (s->substr(0, prefix.size()) != prefix) return false;
  s->remove_prefix(prefix.size());
  return true;
}

// Takes all digits at the front, if there are at least `min` and at most `max` of them.
bool takeNumber(std::string_view* s, std::size_t min, std::size_t max, int* out) {
  std::size_t n = 0;
  int value = 0;
  while (n < s->size() && n <= max && (*s)[n] >= '0' && (*s)[n] <= '9') {
    value = value * 10 + ((*s)[n] - '0');
    ++n;
  }
  if (n < min || n > max) return false;
  s->remove_prefix(n);
  *out = value;
  return true;
}

// Nothing may follow the number but a release version: "03v2".
bool atEnd(std::string_view s) {
  int version = 0;
  return s.empty() || (take(&s, "v") && takeNumber(&s, 1, 1, &version) && s.empty());
}

bool isYear(int number) { return number >= 1900 && number <= 2099; }

struct Numbers {
  int season = -1;
  int first = 0;
  int last = 0;
};

// "e03", "ep3", "e03e04" (after the season, or on their own with two digits).
bool takeEpisodes(std::string_view* s, std::size_t minDigits, Numbers* n) {
  if (!take(s, "ep") && !take(s, "e")) return false;
  if (!takeNumber(s, minDigits, 4, &n->first)) return false;
  n->last = n->first;
  while (!s->empty() && s->front() == 'e') {
    if (!take(s, "ep")) take(s, "e");
    if (!takeNumber(s, 1, 4, &n->last)) return false;
  }
  return n->last >= n->first;
}

// "s01e03", "s01e03e04"
bool parseSeasonEpisode(std::string_view s, Numbers* n) {
  return take(&s, "s") && takeNumber(&s, 1, 4, &n->season) && takeEpisodes(&s, 1, n) && atEnd(s);
}

// "1x03", but not 16x9, 1920x1080 or "10x265"
bool parseCross(std::string_view s, Numbers* n) {
  if (!takeNumber(&s, 1, 2, &n->season) || !take(&s, "x") || !takeNumber(&s, 2, 3, &n->first)) {
    return false;
  }
  n->last = n->first;
  return (n->first < 264 || n->first > 266) && atEnd(s);
}

// A number that stands alone. Years never count, but "One Piece - 1080" does: mistaking a
// resolution for an episode is harmless, because no resolution is one more than another.
bool parseNumber(std::string_view s, std::size_t minDigits, Numbers* n) {
  if (!takeNumber(&s, minDigits, 4, &n->first) || !atEnd(s)) return false;
  n->last = n->first;
  return !isYear(n->first);
}

constexpr std::string_view kEpisodeWords[] = {"episode", "ep", "পর্ব", "এপিসোড"};
constexpr std::string_view kSeasonWords[] = {"season", "সিজন"};

bool isReleaseTag(std::string_view text) {
  static constexpr std::string_view kTags[] = {
      "10bit", "8bit",  "aac",    "ac3",    "amzn",  "av1",    "avc",    "bd",      "bdrip",
      "blu",   "bluray", "brrip", "ddp",    "divx",  "dsnp",   "dual",   "dub",     "dubbed",
      "dvd",   "dvdrip", "end",   "fhd",    "final", "h",      "h264",   "h265",    "hd",
      "hdrip", "hdtv",  "hevc",   "multi",  "nf",    "proper", "remux",  "repack",  "sd",
      "sub",   "subbed", "subs",  "uhd",    "web",   "webdl",  "webrip", "x264",    "x265",
      "xvid"};
  if (std::find(std::begin(kTags), std::end(kTags), text) != std::end(kTags)) return true;
  int number = 0;
  if (!takeNumber(&text, 1, 4, &number)) return false;
  if (text.empty()) return isYear(number);
  return text == "p" || text == "i" || text == "k";  // 1080p, 4k
}

// "Show - 03", "Show.-.03", "Show_-_03", but not "Spider-Man" or "2024-03-05"
bool isSpacedDash(std::string_view gap) {
  const std::size_t dash = gap.find('-');
  const auto space = [](char c) { return c == ' ' || c == '.' || c == '_'; };
  return dash != std::string_view::npos && dash > 0 && space(gap[dash - 1]) && space(gap.back());
}

bool opensBracket(std::string_view gap) { return gap.find_first_of("([{") != std::string_view::npos; }

// Whether the name's words are over at token `i`: only a title after a dash, brackets or release
// tags follow. Tells "Show - 12 [720p]" from "Bruce Willis - 12 Monkeys".
bool wordsEndAt(const std::vector<Token>& t, std::size_t i) {
  return t[i].text.empty() || opensBracket(t[i].gap) || isSpacedDash(t[i].gap) ||
         isReleaseTag(t[i].text);
}

// "03.5" is a special between two episodes. In "S01E03.5.1.x264" the 5 belongs to the sound.
bool isDecimalAt(const std::vector<Token>& t, std::size_t i) {
  return t[i].gap == "." && t[i].text.size() == 1 && t[i].text[0] >= '0' && t[i].text[0] <= '9' &&
         wordsEndAt(t, i + 1);
}

// Where the episode's number is in the name.
struct Match {
  Numbers numbers;
  std::size_t begin = 0;  // tokens [begin, end)
  std::size_t end = 0;
  bool explicitWord = true;  // false: only a number after a dash or in brackets
};

std::optional<Match> matchAt(const std::vector<Token>& t, std::size_t i, int form) {
  Match m;
  m.begin = i;
  m.end = i + 1;
  const std::string_view text = t[i].text;
  switch (form) {
    case 0:
      if (parseSeasonEpisode(text, &m.numbers)) return m;
      break;
    case 1: {
      for (std::string_view word : kEpisodeWords) {
        std::string_view rest = text;
        if (!take(&rest, word)) continue;
        if (rest.empty() && parseNumber(t[i + 1].text, 1, &m.numbers)) {
          m.end = i + 2;
          return m;
        }
        if (parseNumber(rest, 1, &m.numbers)) return m;
      }
      std::string_view rest = text;
      if (!t[i].tag && takeEpisodes(&rest, 2, &m.numbers) && atEnd(rest) &&
          !isYear(m.numbers.first)) {
        return m;
      }
      break;
    }
    case 2:
      if (parseCross(text, &m.numbers)) return m;
      break;
    case 3: {
      m.explicitWord = false;
      if (!parseNumber(text, 2, &m.numbers)) break;
      const std::string& after = t[i + 1].gap;
      const bool boxed = !t[i].gap.empty() && t[i].gap.back() == '[' && !after.empty() &&
                         after.front() == ']';
      if (boxed || (!t[i].tag && isSpacedDash(t[i].gap))) return m;
      break;
    }
  }
  return std::nullopt;
}

// "S01E03-E04", "S01E03-04", "1x03-1x04", "Show - 03-04"
void extendRange(const std::vector<Token>& t, Match* m) {
  while (true) {
    const Token& next = t[m->end];
    Numbers n;
    std::string_view rest = next.text;
    const bool same = (parseSeasonEpisode(next.text, &n) || parseCross(next.text, &n))
                          ? n.season == m->numbers.season
                          : (takeEpisodes(&rest, 1, &n) && atEnd(rest)) ||
                                (next.gap == "-" && parseNumber(next.text, 1, &n));
    if (!same || n.last <= m->numbers.last || n.last - m->numbers.last > 20) return;
    m->numbers.last = n.last;
    ++m->end;
  }
}

// The season may stand apart from the episode: "S2 - 03", "Season 1 Episode 3".
void takeSeasonBefore(const std::vector<Token>& t, Match* m) {
  if (m->numbers.season >= 0 || m->begin == 0) return;
  const std::string_view previous = t[m->begin - 1].text;
  int season = 0;
  std::string_view rest = previous;
  if (take(&rest, "s") && takeNumber(&rest, 1, 4, &season) && rest.empty()) {
    m->numbers.season = season;
    m->begin -= 1;
    return;
  }
  for (std::string_view word : kSeasonWords) {
    rest = previous;
    const bool joined = take(&rest, word);
    if (!joined && (m->begin < 2 || t[m->begin - 2].text != word)) continue;
    if (!takeNumber(&rest, 1, 4, &season) || !rest.empty()) continue;
    m->numbers.season = season;
    m->begin -= joined ? 1 : 2;
    return;
  }
}

std::optional<EpisodeInfo> parseTokens(const std::vector<Token>& t, std::size_t* end = nullptr) {
  // The clearest form wins wherever it is: "Show - 12 - S01E03" is episode 3.
  for (int form = 0; form < 4; ++form) {
    for (std::size_t i = 0; i + 1 < t.size(); ++i) {
      std::optional<Match> m = matchAt(t, i, form);
      if (!m) continue;
      extendRange(t, &*m);
      if (isDecimalAt(t, m->end)) continue;
      if (!m->explicitWord && !t[i].tag && !wordsEndAt(t, m->end)) continue;
      takeSeasonBefore(t, &*m);

      EpisodeInfo info;
      for (std::size_t k = 0; k < m->begin; ++k) {
        if (t[k].tag) continue;
        if (!info.series.empty()) info.series += ' ';
        info.series += t[k].text;
      }
      if (!m->explicitWord) {
        if (info.series.empty()) continue;  // "[01] Some Film"
        for (std::size_t k = m->end; k < t.size() && info.year == 0; ++k) {
          std::string_view rest = t[k].text;
          int year = 0;
          if (takeNumber(&rest, 4, 4, &year) && rest.empty() && isYear(year)) info.year = year;
        }
      }
      info.season = m->numbers.season;
      info.first = m->numbers.first;
      info.last = m->numbers.last;
      if (end) *end = m->end;
      return info;
    }
  }
  return std::nullopt;
}

}  // namespace

namespace {

// A name made ready for comparing, so that sorting a large folder folds each name only once.
struct SortKey {
  explicit SortKey(std::string_view n) : stem(foldAll(fileStem(n))), full(foldAll(n)), name(n) {}

  bool operator<(const SortKey& o) const {
    // Without the extension first, so "Film.mkv" comes before "Film 2.mkv".
    if (const int c = compareNatural(stem, o.stem); c != 0) return c < 0;
    if (const int c = compareNatural(full, o.full); c != 0) return c < 0;
    return name < o.name;
  }

  std::u32string stem;
  std::u32string full;
  std::string name;
};

}  // namespace

bool naturalLess(std::string_view a, std::string_view b) { return SortKey(a) < SortKey(b); }

FolderVideos sortFolderVideos(std::string_view current, const std::vector<std::string>& entries) {
  FolderVideos out;
  bool found = false;
  for (const std::string& entry : entries) {
    if (entry == current) found = true;
    if (entry == current || isVideoName(entry)) out.names.push_back(entry);
  }
  std::string self(current);
  if (!found) {
    // Windows opens "EP 1.MKV" when the file is called "Ep 1.mkv".
    const std::u32string folded = foldAll(current);
    const auto it = std::find_if(out.names.begin(), out.names.end(),
                                 [&](const std::string& n) { return foldAll(n) == folded; });
    if (it != out.names.end()) {
      self = *it;
    } else {
      out.names.push_back(self);
    }
  }
  std::vector<SortKey> keys(out.names.begin(), out.names.end());
  std::sort(keys.begin(), keys.end());
  for (std::size_t i = 0; i < keys.size(); ++i) out.names[i] = std::move(keys[i].name);
  out.current = static_cast<std::size_t>(
      std::find(out.names.begin(), out.names.end(), self) - out.names.begin());
  return out;
}

std::optional<EpisodeInfo> parseEpisode(std::string_view fileName) {
  return parseTokens(tokenize(fileStem(fileName)));
}

std::optional<std::string> findNextEpisode(std::string_view current,
                                           const std::vector<std::string>& entries) {
  const std::vector<Token> currentTokens = tokenize(current);
  const std::optional<EpisodeInfo> now = parseEpisode(current);
  if (!now) return std::nullopt;

  struct Candidate {
    const std::string* name;
    int episode;
    int likeness;  // words shared with the current name
  };
  std::vector<Candidate> next, nextSeason;
  bool laterInSeason = false;
  for (const std::string& entry : entries) {
    if (entry == current || !isVideoName(entry)) continue;
    const std::vector<Token> tokens = tokenize(fileStem(entry));
    std::size_t end = 0;
    const std::optional<EpisodeInfo> e = parseTokens(tokens, &end);
    if (!e || e->series != now->series) continue;
    // "Marvel - 01 - Iron Man (2008)", "Marvel - 02 - Thor (2011)": films, not episodes.
    if (e->year && now->year && e->year != now->year) continue;
    if (std::any_of(tokens.begin() + static_cast<std::ptrdiff_t>(end), tokens.end(),
                    [](const Token& t) { return t.text == "sample" || t.text == "trailer"; })) {
      continue;
    }
    std::vector<Candidate>* list = nullptr;
    if (e->season == now->season) {
      laterInSeason = laterInSeason || e->first > now->last;
      if (e->first == now->last + 1) list = &next;
    } else if (now->season >= 1 && e->season == now->season + 1 && e->first >= 1) {
      list = &nextSeason;
    }
    if (!list) continue;
    const std::vector<Token> all = tokenize(entry);
    const auto shared = std::count_if(currentTokens.begin(), currentTokens.end(), [&](const Token& c) {
      return !c.text.empty() &&
             std::any_of(all.begin(), all.end(), [&](const Token& t) { return t.text == c.text; });
    });
    list->push_back({&entry, e->first, static_cast<int>(shared)});
  }

  if (next.empty() && !laterInSeason) next = std::move(nextSeason);
  if (next.empty()) return std::nullopt;
  const Candidate best = *std::min_element(
      next.begin(), next.end(), [](const Candidate& a, const Candidate& b) {
        if (a.episode != b.episode) return a.episode < b.episode;
        if (a.likeness != b.likeness) return a.likeness > b.likeness;
        return naturalLess(*a.name, *b.name);
      });
  // A season starts at 1, or carries on counting. Anything else: its first episode is missing.
  if (best.episode != 1 && best.episode != now->last + 1) return std::nullopt;
  return *best.name;
}

}  // namespace chobi::core
