// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace chobi::core {

enum class TrackType { Video, Audio, Subtitle };

// Engine-neutral description of one stream. No engine property names leak past this struct.
struct Track {
  std::int64_t id = 0;  // engine track id, unique per type, > 0
  TrackType type = TrackType::Video;
  std::string title;
  std::string language;  // as reported by the container/engine, may be empty
  std::string codec;     // engine codec name ("aac", "ac3", "subrip")
  int channels = 0;      // audio only, 0 when unknown
  std::string externalFile;  // set for subtitle files loaded from disk
  int streamIndex = 0;       // in its file, from 0
  bool isDefault = false;
  bool forced = false;
  bool external = false;
  bool selected = false;
  bool secondary = false;  // subtitles only: shown along with the selected one
  bool hearingImpaired = false;
  bool albumArt = false;  // video only: a cover picture, not a film
};

// Whether there is a film to look at: not with music, even if it has a cover.
inline bool showsVideo(const std::vector<Track>& tracks) {
  return std::any_of(tracks.begin(), tracks.end(), [](const Track& t) {
    return t.type == TrackType::Video && t.selected && !t.albumArt;
  });
}

// Subtitles that are pictures, not text.
inline bool isPictureSubtitle(const Track& t) {
  return t.type == TrackType::Subtitle &&
         (t.codec == "hdmv_pgs_subtitle" || t.codec == "dvd_subtitle" ||
          t.codec == "dvb_subtitle" || t.codec == "xsub");
}

}  // namespace chobi::core
