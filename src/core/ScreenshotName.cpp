// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ScreenshotName.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Language.h"

namespace chobi::core {
namespace {

// Linux allows 255 bytes for a name, Windows 259 characters for the whole path.
constexpr std::size_t kMaxTitleBytes = 160;

bool allowed(char c) {
  const auto u = static_cast<unsigned char>(c);
  return u >= 0x20 && u != 0x7f && std::string_view("<>:\"/\\|?*").find(c) == std::string_view::npos;
}

// Bytes at the start of `text` that make up a character which only confuses: control characters
// beyond ASCII, and the ones that turn the writing direction around ("gnp.exe" for "exe.png").
std::size_t invisible(std::string_view text) {
  const auto at = [text](std::size_t i) {
    return i < text.size() ? static_cast<unsigned char>(text[i]) : 0u;
  };
  if (at(0) == 0xc2 && at(1) >= 0x80 && at(1) <= 0x9f) return 2;  // U+0080-009F
  if (at(0) != 0xe2) return 0;
  if (at(1) == 0x80 && (at(2) == 0x8e || at(2) == 0x8f || (at(2) >= 0xaa && at(2) <= 0xae))) {
    return 3;  // U+200E, U+200F, U+202A-202E
  }
  return at(1) == 0x81 && at(2) >= 0xa6 && at(2) <= 0xa9 ? 3 : 0;  // U+2066-2069
}

bool isContinuation(char c) { return (static_cast<unsigned char>(c) & 0xc0) == 0x80; }

// Windows ends names in neither, and on Linux a dot in front hides the file.
void trim(std::string* text) {
  constexpr const char* kUnwanted = " .";
  text->erase(0, std::min(text->find_first_not_of(kUnwanted), text->size()));
  text->erase(text->find_last_not_of(kUnwanted) + 1);
}

// "con", "Aux.1", "COM3": devices on Windows, whatever follows the first dot.
bool isDeviceName(std::string_view title) {
  std::string name = toLowerAscii(title.substr(0, title.find('.')));
  name.erase(name.find_last_not_of(' ') + 1);
  for (const char* device : {"con", "prn", "aux", "nul", "conin$", "conout$"}) {
    if (name == device) return true;
  }
  if (name.compare(0, 3, "com") != 0 && name.compare(0, 3, "lpt") != 0) return false;
  const std::string number = name.substr(3);
  return (number.size() == 1 && number[0] >= '0' && number[0] <= '9') || number == "\u00b9" ||
         number == "\u00b2" || number == "\u00b3";
}

std::string safeTitle(std::string_view title) {
  std::string out;
  for (std::size_t i = 0; i < title.size(); ++i) {
    if (const std::size_t skip = invisible(title.substr(i))) {
      i += skip - 1;
      continue;
    }
    char c = title[i];
    if (!allowed(c)) c = ' ';
    if (c == ' ' && !out.empty() && out.back() == ' ') continue;
    out += c;
  }
  trim(&out);
  if (out.size() > kMaxTitleBytes) {
    std::size_t end = kMaxTitleBytes;
    while (end > 0 && isContinuation(out[end])) --end;  // not in the middle of a character
    out.erase(end);
    trim(&out);
  }
  if (out.empty()) return "Chobi";
  return isDeviceName(out) ? "_" + out : out;
}

std::string timeText(double seconds) {
  if (!std::isfinite(seconds) || seconds < 0) seconds = 0;
  const long long total = static_cast<long long>(std::min(seconds, 1e9));
  char time[48];
  std::snprintf(time, sizeof time, "%02lld-%02lld-%02lld", total / 3600, total / 60 % 60, total % 60);
  return time;
}

std::string fileName(std::string_view title, const std::string& time, int attempt,
                     const char* extension) {
  std::string name = safeTitle(title) + " " + time;
  if (attempt > 1) name += " (" + std::to_string(attempt) + ")";
  return name + extension;
}

}  // namespace

std::string screenshotFileName(std::string_view title, double seconds, int attempt) {
  return fileName(title, timeText(seconds), attempt, ".png");
}

std::string clipFileName(std::string_view title, double start, double end, int attempt) {
  return fileName(title, timeText(start) + " to " + timeText(end), attempt, ".mp4");
}

}  // namespace chobi::core
