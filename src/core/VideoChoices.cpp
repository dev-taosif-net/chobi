// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/VideoChoices.h"

#include <charconv>
#include <cmath>

#include "core/PictureFit.h"
#include "core/PlaybackController.h"

namespace chobi::core {
namespace {

template <typename T>
bool readNumber(std::string_view s, T* out) {
  const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), *out);
  return ec == std::errc() && ptr == s.data() + s.size();
}

std::string withDecimals(double v) {
  char buf[64];
  const auto [ptr, ec] = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::fixed, 1);
  return ec == std::errc() ? std::string(buf, ptr) : std::string("0");
}

}  // namespace

bool VideoChoices::operator==(const VideoChoices& o) const {
  return subtitleDelay == o.subtitleDelay && audioTrack == o.audioTrack && subtitle == o.subtitle &&
         aspectRatio == o.aspectRatio && zoom == o.zoom && rotation == o.rotation &&
         brightness == o.brightness && contrast == o.contrast && deinterlace == o.deinterlace;
}

std::string serialize(const VideoChoices& c) {
  std::string out;
  const auto add = [&out](const char* name, const std::string& value) {
    if (!out.empty()) out += ' ';
    out += name;
    out += '=';
    out += value;
  };
  if (c.subtitleDelay != 0) add("delay", withDecimals(c.subtitleDelay));
  if (c.audioTrack > 0) add("audio", std::to_string(c.audioTrack));
  for (const AspectRatio& a : kAspectRatios) {
    if (a.value > 0 && a.value == c.aspectRatio) add("aspect", a.name);
  }
  if (c.zoom != 1) add("zoom", withDecimals(c.zoom));
  if (c.rotation != 0) add("rotate", std::to_string(c.rotation));
  if (c.brightness != 0) add("brightness", std::to_string(c.brightness));
  if (c.contrast != 0) add("contrast", std::to_string(c.contrast));
  if (c.deinterlace) add("deinterlace", "1");
  if (!c.subtitle.empty()) add("subtitle", c.subtitle);  // last: a file name may have spaces
  return out;
}

VideoChoices parseVideoChoices(std::string_view text) {
  VideoChoices c;
  while (!text.empty()) {
    const std::size_t equals = text.find('=');
    if (equals == std::string_view::npos) break;
    const std::string_view name = text.substr(0, equals);
    text.remove_prefix(equals + 1);
    if (name == "subtitle") {
      c.subtitle = text;
      break;
    }
    const std::size_t space = text.find(' ');
    const std::string_view value = text.substr(0, space);
    text = space == std::string_view::npos ? std::string_view() : text.substr(space + 1);

    double number = 0;
    std::int64_t whole = 0;
    const bool isNumber = readNumber(value, &number) && std::isfinite(number);
    const bool isWhole = readNumber(value, &whole);
    if (name == "delay" && isNumber) c.subtitleDelay = clampSubtitleDelay(number);
    if (name == "audio" && isWhole && whole > 0) c.audioTrack = whole;
    if (name == "zoom" && isNumber) c.zoom = clampZoom(number);
    if (name == "rotate" && isWhole && (whole == 90 || whole == 180 || whole == 270)) {
      c.rotation = static_cast<int>(whole);
    }
    if (name == "brightness" && isWhole)
      c.brightness = clampPictureLevel(static_cast<double>(whole));
    if (name == "contrast" && isWhole) c.contrast = clampPictureLevel(static_cast<double>(whole));
    if (name == "deinterlace") c.deinterlace = value == "1";
    if (name == "aspect") {
      for (const AspectRatio& a : kAspectRatios) {
        if (a.value > 0 && value == a.name) c.aspectRatio = a.value;
      }
    }
  }
  return c;
}

std::string subtitleName(const Track& track) {
  if (track.externalFile.empty()) return "#" + std::to_string(track.id);
  const std::size_t slash = track.externalFile.find_last_of("/\\");
  // An .idx file holds several.
  return std::to_string(track.streamIndex) + ":" +
         (slash == std::string::npos ? track.externalFile : track.externalFile.substr(slash + 1));
}

std::int64_t subtitleNamed(const std::vector<Track>& tracks, std::string_view name) {
  if (name.empty()) return 0;
  for (const Track& t : tracks) {
    if (t.type == TrackType::Subtitle && subtitleName(t) == name) return t.id;
  }
  return 0;
}

}  // namespace chobi::core
