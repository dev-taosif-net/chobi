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
  for (char c : title) {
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

}  // namespace

std::string screenshotFileName(std::string_view title, double seconds, int attempt) {
  if (!std::isfinite(seconds) || seconds < 0) seconds = 0;
  const long long total = static_cast<long long>(std::min(seconds, 1e9));
  char time[48];
  std::snprintf(time, sizeof time, " %02lld-%02lld-%02lld", total / 3600, total / 60 % 60, total % 60);
  std::string name = safeTitle(title) + time;
  if (attempt > 1) name += " (" + std::to_string(attempt) + ")";
  return name + ".png";
}

}  // namespace chobi::core
