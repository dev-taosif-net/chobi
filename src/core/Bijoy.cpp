// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Bijoy.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

#include "core/Language.h"

namespace chobi::core {
namespace {

constexpr char32_t kHasant = 0x09CD;
constexpr char32_t kNoJoiner = 0x200C;
constexpr char32_t kJoiner = 0x200D;
constexpr char32_t kReph = 0xE000;       // র্ typed after the letters it stands on
constexpr char32_t kEndHasant = 0xE001;  // a hasant to be seen, not one that joins

// Text ----------------------------------------------------------------------------------------

void append(std::string* out, char32_t c) {
  if (c < 0x80) {
    *out += static_cast<char>(c);
  } else if (c < 0x800) {
    *out += static_cast<char>(0xC0 | (c >> 6));
    *out += static_cast<char>(0x80 | (c & 0x3F));
  } else if (c < 0x10000) {
    *out += static_cast<char>(0xE0 | (c >> 12));
    *out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    *out += static_cast<char>(0x80 | (c & 0x3F));
  } else {
    *out += static_cast<char>(0xF0 | (c >> 18));
    *out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
    *out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    *out += static_cast<char>(0x80 | (c & 0x3F));
  }
}

std::string toUtf8(std::u32string_view text) {
  std::string out;
  out.reserve(text.size() * 3);
  for (char32_t c : text) append(&out, c);
  return out;
}

// Nothing if it isn't valid UTF-8.
std::optional<std::u32string> fromUtf8(std::string_view s) {
  std::u32string out;
  out.reserve(s.size());
  for (std::size_t i = 0; i < s.size();) {
    const auto first = static_cast<unsigned char>(s[i]);
    const std::size_t length = first < 0x80             ? 1
                               : (first & 0xE0) == 0xC0 ? 2
                               : (first & 0xF0) == 0xE0 ? 3
                               : (first & 0xF8) == 0xF0 ? 4
                                                        : 0;
    if (length == 0 || i + length > s.size()) return std::nullopt;
    char32_t c = length == 1 ? first : first & (0x7F >> length);
    for (std::size_t k = 1; k < length; ++k) {
      const auto next = static_cast<unsigned char>(s[i + k]);
      if ((next & 0xC0) != 0x80) return std::nullopt;
      c = (c << 6) | (next & 0x3F);
    }
    constexpr char32_t kLeast[] = {0, 0, 0x80, 0x800, 0x10000};
    if (c < kLeast[length] || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) return std::nullopt;
    out += c;
    i += length;
  }
  return out;
}

// Windows-1252, what 0x80 to 0x9F are there.
constexpr char16_t kCp1252[] = {0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
                                0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};

// UTF-16 and UTF-8 as such, anything else as Windows-1252: that is what Bijoy was typed in.
std::u32string decode(std::string_view s) {
  const auto byte = [&s](std::size_t i) { return static_cast<unsigned char>(s[i]); };
  if (s.size() >= 2 &&
      ((byte(0) == 0xFF && byte(1) == 0xFE) || (byte(0) == 0xFE && byte(1) == 0xFF))) {
    const std::size_t high = byte(0) == 0xFF ? 1 : 0;
    std::u32string out;
    for (std::size_t i = 2; i + 1 < s.size(); i += 2) {
      const char32_t c = static_cast<char32_t>(byte(i + high)) << 8 | byte(i + 1 - high);
      if (c >= 0xDC00 && c < 0xE000 && !out.empty() && out.back() >= 0xD800 &&
          out.back() < 0xDC00) {
        out.back() = 0x10000 + ((out.back() - 0xD800) << 10) + (c - 0xDC00);
      } else {
        out += c;
      }
    }
    for (char32_t& c : out) {
      if (c >= 0xD800 && c < 0xE000) c = 0xFFFD;  // half of a pair
    }
    return out;
  }
  if (s.substr(0, 3) == "\xEF\xBB\xBF") s.remove_prefix(3);
  if (std::optional<std::u32string> text = fromUtf8(s)) return *std::move(text);
  std::u32string out;
  out.reserve(s.size());
  for (std::size_t i = 0; i < s.size(); ++i) {
    out +=
        byte(i) >= 0x80 && byte(i) < 0xA0 ? char32_t{kCp1252[byte(i) - 0x80]} : char32_t{byte(i)};
  }
  return out;
}

// Letters -------------------------------------------------------------------------------------

// What each character draws. Half letters end in a hasant and parts below a letter begin with one,
// so most of the hundreds of joined letters come together by themselves: "š" + "Í" is ন্ত.
constexpr std::pair<char32_t, std::u32string_view> kLetters[] = {
    {U'A', U"অ"}, {U'B', U"ই"}, {U'C', U"ঈ"}, {U'D', U"উ"}, {U'E', U"ঊ"}, {U'F', U"ঋ"},
    {U'G', U"এ"}, {U'H', U"ঐ"}, {U'I', U"ও"}, {U'J', U"ঔ"}, {U'K', U"ক"}, {U'L', U"খ"},
    {U'M', U"গ"}, {U'N', U"ঘ"}, {U'O', U"ঙ"}, {U'P', U"চ"}, {U'Q', U"ছ"}, {U'R', U"জ"},
    {U'S', U"ঝ"}, {U'T', U"ঞ"}, {U'U', U"ট"}, {U'V', U"ঠ"}, {U'W', U"ড"}, {U'X', U"ঢ"},
    {U'Y', U"ণ"}, {U'Z', U"ত"}, {U'_', U"থ"}, {U'`', U"দ"}, {U'a', U"ধ"}, {U'b', U"ন"},
    {U'c', U"প"}, {U'd', U"ফ"}, {U'e', U"ব"}, {U'f', U"ভ"}, {U'g', U"ম"}, {U'h', U"য"},
    {U'i', U"র"}, {U'j', U"ল"}, {U'k', U"শ"}, {U'l', U"ষ"}, {U'm', U"স"}, {U'n', U"হ"},
    {U'o', U"\u09DC"}, {U'p', U"\u09DD"}, {U'q', U"\u09DF"}, {U'r', U"ৎ"}, {U's', U"ং"},
    {U't', U"ঃ"}, {U'u', U"ঁ"},
    {U'0', U"০"}, {U'1', U"১"}, {U'2', U"২"}, {U'3', U"৩"}, {U'4', U"৪"}, {U'5', U"৫"},
    {U'6', U"৬"}, {U'7', U"৭"}, {U'8', U"৮"}, {U'9', U"৯"}, {U'|', U"।"},
    // Vowel signs
    {U'v', U"া"}, {U'w', U"ি"}, {U'x', U"ী"}, {U'y', U"ু"}, {U'z', U"ু"}, {U'~', U"ূ"},
    {U'\u201C', U"ু"}, {U'\u2013', U"ু"}, {U'\u00E6', U"ু"}, {U'\u0192', U"ূ"},
    {U'\u201A', U"ূ"}, {U'\u201E', U"ৃ"}, {U'\u2026', U"ৃ"}, {U'\u2020', U"ে"},
    {U'\u2021', U"ে"}, {U'\u02C6', U"ৈ"}, {U'\u2030', U"ৈ"}, {U'\u0160', U"ৗ"},
    // Punctuation, and the hasant
    {U'\u00D0', U"–"}, {U'\u00D1', U"—"}, {U'\u00D2', U"“"}, {U'\u00D3', U"”"},
    {U'\u00D4', U"‘"}, {U'\u00D5', U"’"}, {U'&', U"\uE001"}, {U'\u00A9', U"\uE000"},
    // Half letters, for the one that follows
    {U'\u201D', U"চ্"}, {U'\u02DC', U"দ্"}, {U'\u2122', U"দ্"}, {U'\u0161', U"ন্"},
    {U'\u203A', U"ন্"}, {U'\u00A4', U"ম্"}, {U'\u00AE', U"ষ্"}, {U'\u00AF', U"স্"},
    {U'\u2022', U"ঙ্"},
    // Parts below the letter before
    {U'\u2018', U"্তু"}, {U'\u2019', U"্থ"}, {U'\u2039', U"্ক"}, {U'\u0152', U"্ক্র"},
    {U'\u2014', U"্ত"}, {U'\u00CD', U"্ত"}, {U'\u0153', U"্ন"}, {U'\u0178', U"্ব"},
    {U'^', U"্ব"}, {U'\u00A1', U"্ব"}, {U'\u00A6', U"্ব"}, {U'\u00A2', U"্ভ"},
    {U'\u00A3', U"্ভ্র"}, {U'\u00A5', U"্ম"}, {U'\u00A7', U"্ম"}, {U'\u00A8', U"্য"},
    {U'\u00AA', U"্র"}, {U'\u00AB', U"্র"}, {U'\u00D6', U"্র"}, {U'\u00AC', U"্ল"},
    {U'\u00AD', U"্ল"}, {U'\u00F8', U"্ল"}, {U'\u00BF', U"্ত্র"}, {U'\u00E8', U"্ণ"},
    {U'\u00FA', U"্প"},
    // Joined letters with a character of their own
    {U'\u00B0', U"ক্ক"}, {U'\u00B1', U"ক্ট"}, {U'\u00B2', U"ক্ষ্ম"}, {U'\u00B3', U"ক্ত"},
    {U'\u00B4', U"ক্ম"}, {U'\u00B5', U"ক্র"}, {U'\u00B6', U"ক্ষ"}, {U'\u00FF', U"ক্ষ"},
    {U'\u00B7', U"ক্স"}, {U'\u00B8', U"গু"}, {U'\u00B9', U"জ্ঞ"}, {U'\u00BA', U"গ্দ"},
    {U'\u00BB', U"গ্ধ"}, {U'\u00BC', U"ঙ্ক"}, {U'\u00BD', U"ঙ্গ"}, {U'\u00BE', U"জ্জ"},
    {U'\u00C0', U"জ্ঝ"}, {U'\u00C1', U"জ্ঞ"}, {U'\u00C2', U"ঞ্চ"}, {U'\u00C3', U"ঞ্ছ"},
    {U'\u00C4', U"ঞ্জ"}, {U'\u00C5', U"ঞ্ঝ"}, {U'\u00C6', U"ট্ট"}, {U'\u00C7', U"ড্ড"},
    {U'\u00C8', U"ণ্ট"}, {U'\u00C9', U"ণ্ঠ"}, {U'\u00CA', U"ণ্ড"}, {U'\u00CB', U"ত্ত"},
    {U'\u00CC', U"ত্থ"}, {U'\u00CE', U"ত্র"}, {U'\u00CF', U"দ্দ"}, {U'\u00D7', U"দ্ধ"},
    {U'\u00D8', U"দ্ব"}, {U'\u00D9', U"দ্ম"}, {U'\u00DA', U"ন্ঠ"}, {U'\u00DB', U"ন্ড"},
    {U'\u00DC', U"ন্ধ"}, {U'\u00DD', U"ন্স"}, {U'\u00DE', U"প্ট"}, {U'\u00DF', U"প্ত"},
    {U'\u00E0', U"প্প"}, {U'\u00E1', U"প্স"}, {U'\u00E2', U"ব্জ"}, {U'\u00E3', U"ব্দ"},
    {U'\u00E4', U"ব্ধ"}, {U'\u00E5', U"ভ্র"}, {U'\u00E7', U"ম্ফ"}, {U'\u00E9', U"ল্ক"},
    {U'\u00EA', U"ল্গ"}, {U'\u00EB', U"ল্ট"}, {U'\u00EC', U"ল্ড"}, {U'\u00ED', U"ল্প"},
    {U'\u00EE', U"ল্ফ"}, {U'\u00EF', U"শু"}, {U'\u00F0', U"শ্চ"}, {U'\u00F1', U"শ্ছ"},
    {U'\u00F2', U"ষ্ণ"}, {U'\u00F3', U"ষ্ট"}, {U'\u00F4', U"ষ্ঠ"}, {U'\u00F5', U"ষ্ফ"},
    {U'\u00F6', U"স্খ"}, {U'\u00F7', U"স্ট"}, {U'\u00F9', U"স্ফ"}, {U'\u00FB', U"হু"},
    {U'\u00FC', U"হৃ"}, {U'\u00FD', U"হ্ন"}, {U'\u00FE', U"হ্ম"}};

std::u32string_view lettersFor(char32_t c) {
  for (const auto& [from, to] : kLetters) {
    if (from == c) return to;
  }
  return {};
}

bool isConsonant(char32_t c) {
  return (c >= 0x0995 && c <= 0x09B9) || c == 0x09DC || c == 0x09DD || c == 0x09DF;
}
bool isSignBefore(char32_t c) { return c == U'ি' || c == U'ে' || c == U'ৈ'; }  // drawn to the left
bool isSignAfter(char32_t c) {
  return c == U'া' || c == U'ী' || c == U'ু' || c == U'ূ' || c == U'ৃ' || c == 0x09D7;
}

// Unicode writes what is spoken, Bijoy what is seen from left to right: the signs ি ে ৈ before
// their letters and the reph after them. Puts them in their places, syllable by syllable.
std::u32string reorder(std::u32string_view s) {
  std::u32string out;
  out.reserve(s.size() + 8);
  for (std::size_t i = 0; i < s.size();) {
    char32_t before = 0, after = 0;
    std::u32string letters, marks;
    bool reph = false;
    const std::size_t start = i;
    if (isSignBefore(s[i])) before = s[i++];
    for (; i < s.size(); ++i) {
      const char32_t c = s[i];
      const bool open = !letters.empty() && letters.back() == kHasant;  // waits for a letter
      if (isConsonant(c)) {
        if (!letters.empty() && !open) break;
        letters += c;
      } else if (letters.empty()) {
        break;
      } else if (c == kHasant) {
        // Two parts that both bring one: "¤" + "§" is ম + ্ + ্ + ম.
        if (open) continue;
        // র + ্য would be a reph on য. The joiner makes it the ya-phala that is meant, as in
        // র‍্যাব.
        if (letters == U"র" && i + 1 < s.size() && s[i + 1] == U'য') letters += kJoiner;
        letters += c;
      } else if (c == kReph) {
        reph = true;
      } else if (isSignAfter(c) && after == 0) {
        after = c;
      } else if (c == U'ঁ' && marks.empty()) {
        marks += c;
      } else {
        break;
      }
    }
    if (letters.empty()) {  // no syllable: as it is
      if (before == 0) {
        i = start + 1;
        const char32_t c = s[start];
        if (c == U'া' && !out.empty() && out.back() == U'অ') {
          out.back() = U'আ';
        } else if (c == kReph) {
          out += U"র্";
        } else if (c == kEndHasant) {
          out += kHasant;
          out += kNoJoiner;  // or it would join the letter that follows
        } else {
          out += c;
        }
      } else {
        out += before;
      }
      continue;
    }
    if (reph) out += U"র্";
    out += letters;
    if (before == U'ে' && after == U'া') {
      out += U'ো';
    } else if (before == U'ে' && after == 0x09D7) {
      out += U'ৌ';
    } else {
      if (before != 0) out += before;
      if (after != 0) out += after;
    }
    out += marks;
  }
  return out;
}

bool isSpace(char32_t c) {
  return c == U' ' || c == U'\t' || c == U'\r' || c == U'\n' || c == 0xA0;
}

// Web addresses are in Latin letters also in such subtitles: "www.example.com", "a@b.net".
bool isAddress(std::u32string_view word) {
  const auto has = [word](std::u32string_view part) { return word.find(part) != word.npos; };
  return has(U"www.") || has(U"://") || has(U".com") || has(U".net") || has(U".org") || has(U"@");
}

std::u32string convert(std::u32string_view text) {
  std::u32string out, letters;
  const auto flush = [&] {
    out += reorder(letters);
    letters.clear();
  };
  for (std::size_t i = 0; i < text.size();) {
    std::size_t end = i;
    while (end < text.size() && !isSpace(text[end])) ++end;
    const std::u32string_view word = text.substr(i, end - i);
    if (isAddress(word)) {
      flush();
      out += word;
    } else {
      for (char32_t c : word) {
        const std::u32string_view to = lettersFor(c);
        if (to.empty()) {
          letters += c;
        } else {
          letters += to;
        }
      }
    }
    flush();
    while (end < text.size() && isSpace(text[end])) out += text[end++];
    i = end;
  }
  return out;
}

bool hasBangla(std::u32string_view text) {
  return std::any_of(text.begin(), text.end(),
                     [](char32_t c) { return c >= 0x0980 && c < 0x0A00; });
}

// The sign ে is a dagger, which no language writes, and া, the most common sign of all, a "v",
// which is rare in others. In text of other old encodings, read as if it were this one, daggers
// do occur, but there most letters are not Latin ones.
bool looksLikeBijoy(std::u32string_view text) {
  if (hasBangla(text)) return false;
  std::size_t latin = 0, v = 0, others = 0, daggers = 0;
  for (char32_t c : text) {
    if ((c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z')) {
      ++latin;
      if (c == U'v') ++v;
    } else if (c == 0x2020 || c == 0x2021) {
      ++daggers;
    } else if (c >= 0x80 && !isSpace(c)) {
      ++others;
    }
  }
  return daggers >= 3 && v * 20 >= latin && daggers * 100 >= latin && others < latin;
}

// Files ---------------------------------------------------------------------------------------

std::u32string lower(std::u32string_view s) {
  std::u32string out(s);
  for (char32_t& c : out) {
    if (c >= U'A' && c <= U'Z') c += U'a' - U'A';
  }
  return out;
}

std::u32string_view trimmed(std::u32string_view s) {
  while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
  while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
  return s;
}

bool startsWith(std::u32string_view s, std::u32string_view with) {
  return s.substr(0, with.size()) == with;
}

// "SutonnyMJ", "@KarnaphuliMJ"; the Unicode fonts of the same maker end in "OMJ".
bool isBijoyFont(std::u32string_view name) {
  name = trimmed(name);
  const auto endsWith = [name](std::u32string_view end) {
    return name.size() >= end.size() && name.substr(name.size() - end.size()) == end;
  };
  return endsWith(U"MJ") && !endsWith(U"OMJ");
}

// A piece of the file. Those with text for the viewer may get converted, the rest never.
struct Piece {
  enum Kind { Markup, Plain, Bijoy } kind;
  std::u32string text;
};
using Pieces = std::vector<Piece>;

template <typename F>
void forEachLine(std::u32string_view text, F f) {
  while (!text.empty()) {
    const std::size_t end = text.find(U'\n');
    const std::size_t length = end == text.npos ? text.size() : end + 1;
    f(text.substr(0, length));  // with its line break
    text.remove_prefix(length);
  }
}

// The value of face="..." in a <font> tag, as a range of the tag.
std::pair<std::size_t, std::size_t> faceIn(std::u32string_view tag) {
  std::size_t at = lower(tag).find(U"face=");
  if (at == tag.npos) return {0, 0};
  at += 5;
  if (at < tag.size() && (tag[at] == U'"' || tag[at] == U'\'')) {
    const std::size_t end = tag.find(tag[at], at + 1);
    return end == tag.npos ? std::pair<std::size_t, std::size_t>{0, 0} : std::pair{at + 1, end};
  }
  return {at, std::min(tag.find_first_of(U" >", at), tag.size())};
}

// SubRip and WebVTT: the lines below each line with the times, up to an empty one.
Pieces readCues(std::u32string_view file, std::u32string_view font) {
  Pieces out;
  bool inCue = false;
  std::vector<bool> fonts;  // the <font> tags open now: whether a Bijoy one
  forEachLine(file, [&](std::u32string_view line) {
    const bool times = line.find(U"-->") != line.npos;
    if (times || trimmed(line).empty()) {
      inCue = times;
      fonts.clear();
    }
    if (times || !inCue) {
      out.push_back({Piece::Markup, std::u32string(line)});
      return;
    }
    while (!line.empty()) {
      const bool tag = line.front() == U'<' || line.front() == U'{';
      const std::size_t close = tag ? line.find(line.front() == U'<' ? U'>' : U'}') : line.npos;
      if (tag && close != line.npos) {
        std::u32string text(line.substr(0, close + 1));
        const std::u32string name = lower(text.substr(0, 5));
        if (name == U"<font") {
          const auto [from, to] = faceIn(text);
          const bool bijoy = isBijoyFont(std::u32string_view(text).substr(from, to - from));
          if (bijoy) text.replace(from, to - from, font);
          fonts.push_back(bijoy || (from == to && !fonts.empty() && fonts.back()));
        } else if (name == U"</fon" && !fonts.empty()) {
          fonts.pop_back();
        }
        out.push_back({Piece::Markup, std::move(text)});
        line.remove_prefix(close + 1);
        continue;
      }
      const std::size_t end = std::min(line.find_first_of(U"<{", 1), line.size());
      out.push_back({!fonts.empty() && fonts.back() ? Piece::Bijoy : Piece::Plain,
                     std::u32string(line.substr(0, end))});
      line.remove_prefix(end);
    }
  });
  return out;
}

// The fields of a line like "Style: a,b,c", as ranges in it; the last one takes the rest.
std::vector<std::pair<std::size_t, std::size_t>> fieldsOf(std::u32string_view line,
                                                          std::size_t count) {
  std::vector<std::pair<std::size_t, std::size_t>> out;
  std::size_t at = line.find(U':') + 1;
  const std::size_t end = line.find_last_not_of(U"\r\n") + 1;
  while (out.size() + 1 < count) {
    const std::size_t comma = line.find(U',', at);
    if (comma == line.npos) break;
    out.emplace_back(at, comma);
    at = comma + 1;
  }
  out.emplace_back(at, std::max(at, end));
  return out;
}

// Advanced SubStation: the last field of each "Dialogue:" line. The style says the font.
Pieces readScript(std::u32string_view file, std::u32string_view font) {
  Pieces out;
  std::vector<std::u32string> columns;                  // of the section
  std::vector<std::pair<std::u32string, bool>> styles;  // whether in a Bijoy font
  const auto column = [&columns](std::u32string_view name) {
    return static_cast<std::size_t>(std::find(columns.begin(), columns.end(), name) -
                                    columns.begin());
  };
  const auto styleIsBijoy = [&styles](std::u32string_view name) {
    name = trimmed(name);
    if (startsWith(name, U"*")) name.remove_prefix(1);
    for (const auto& [known, bijoy] : styles) {
      if (known == name) return bijoy;
    }
    return false;
  };
  const auto field = [](std::u32string_view line, std::pair<std::size_t, std::size_t> range) {
    return line.substr(range.first, range.second - range.first);
  };
  forEachLine(file, [&](std::u32string_view line) {
    if (startsWith(line, U"Format:")) {
      columns.clear();
      for (const auto& range : fieldsOf(line, line.size())) {
        columns.push_back(lower(trimmed(field(line, range))));
      }
    } else if (startsWith(line, U"Style:")) {
      const auto fields = fieldsOf(line, columns.size());
      const std::size_t name = column(U"name"), face = column(U"fontname");
      if (name < fields.size() && face < fields.size()) {
        const bool bijoy = isBijoyFont(field(line, fields[face]));
        styles.emplace_back(trimmed(field(line, fields[name])), bijoy);
        if (bijoy) {
          std::u32string text(line);
          text.replace(fields[face].first, fields[face].second - fields[face].first, font);
          out.push_back({Piece::Markup, std::move(text)});
          return;
        }
      }
    } else if (startsWith(line, U"Dialogue:") && !columns.empty()) {
      const auto fields = fieldsOf(line, columns.size());
      const std::size_t style = column(U"style");
      if (fields.size() == columns.size() && columns.back() == U"text") {
        const bool styled = style < fields.size() && styleIsBijoy(field(line, fields[style]));
        bool bijoy = styled, drawing = false;
        out.push_back({Piece::Markup, std::u32string(line.substr(0, fields.back().first))});
        std::u32string_view text = line.substr(fields.back().first);
        while (!text.empty()) {
          std::size_t end = 0;
          if (text.front() == U'{' && (end = text.find(U'}')) != text.npos) {
            std::u32string tags(text.substr(0, end + 1));
            for (std::size_t at = 0; (at = tags.find(U'\\', at)) != tags.npos;) {
              const std::size_t stop = std::min(tags.find_first_of(U"\\}", at + 1), tags.size());
              const std::u32string_view tag =
                  std::u32string_view(tags).substr(at + 1, stop - at - 1);
              if (startsWith(tag, U"fn")) {
                const std::u32string_view name = tag.substr(2);
                bijoy = trimmed(name).empty() ? styled : isBijoyFont(name);
                if (bijoy && !trimmed(name).empty()) {
                  tags.replace(at + 3, stop - at - 3, font);
                }
              } else if (startsWith(tag, U"r")) {
                bijoy = tag.size() == 1 ? styled : styleIsBijoy(tag.substr(1));
              } else if (tag.size() == 2 && tag[0] == U'p') {
                drawing = tag[1] != U'0';  // the text is the lines of a picture
              }
              ++at;
            }
            out.push_back({Piece::Markup, std::move(tags)});
            text.remove_prefix(end + 1);
          } else if (text.size() > 1 && text.front() == U'\\') {  // \N, \n and \h
            out.push_back({Piece::Markup, std::u32string(text.substr(0, 2))});
            text.remove_prefix(2);
          } else {
            end = std::min(text.find_first_of(U"{\\", 1), text.size());
            out.push_back({drawing ? Piece::Markup
                           : bijoy ? Piece::Bijoy
                                   : Piece::Plain,
                           std::u32string(text.substr(0, end))});
            text.remove_prefix(end);
          }
        }
        return;
      }
    }
    out.push_back({Piece::Markup, std::u32string(line)});
  });
  return out;
}

}  // namespace

std::string bijoyToUnicode(std::string_view text) { return toUtf8(convert(decode(text))); }

bool looksLikeBijoy(std::string_view text) {
  return looksLikeBijoy(std::u32string_view(decode(text)));
}

std::optional<std::string> convertBijoySubtitles(std::string_view file, SubtitleKind kind,
                                                 std::string_view font) {
  const std::u32string text = decode(file), newFont = decode(font);
  Pieces pieces = kind == SubtitleKind::Ass ? readScript(text, newFont) : readCues(text, newFont);
  std::u32string plain;
  for (const Piece& p : pieces) {
    if (p.kind == Piece::Plain) plain += p.text;
  }
  const bool all = looksLikeBijoy(std::u32string_view(plain));
  bool found = false;
  std::string out;
  out.reserve(file.size() * 3);
  for (const Piece& p : pieces) {
    // Somebody may have changed the text and not the font.
    if ((p.kind == Piece::Bijoy || (p.kind == Piece::Plain && all)) && !hasBangla(p.text)) {
      found = found || !trimmed(p.text).empty();
      out += toUtf8(convert(p.text));
    } else {
      out += toUtf8(p.text);
    }
  }
  if (!found) return std::nullopt;
  return out;
}

}  // namespace chobi::core
