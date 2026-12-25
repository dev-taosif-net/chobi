// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/NowPlaying.h"

#include <cmath>
#include <tuple>

namespace chobi::core {
namespace {

// Whole seconds are shown. Less than one would make a busy moment look like a seek.
constexpr double kNoticeableSeconds = 1.0;

auto fields(const NowPlaying& n) {
  return std::tie(n.status, n.id, n.title, n.duration, n.speed, n.volume, n.hasNeighbours);
}

}  // namespace

bool operator==(const NowPlaying& a, const NowPlaying& b) { return fields(a) == fields(b); }

NowPlaying nowPlaying(const PlaybackState& state, const OpenVideo& video) {
  NowPlaying now;
  now.speed = state.speed;
  now.volume = state.volume;
  now.hasNeighbours = video.hasNeighbours;  // also after a broken file: next leaves it behind
  if (!video.opening && !state.loaded) return now;
  now.id = video.id;
  now.title = video.title;
  if (video.opening) {  // it starts by itself, so controls don't flicker between two videos
    now.status = NowPlaying::Status::Playing;
    return now;
  }
  now.status = state.paused || state.eofReached ? NowPlaying::Status::Paused
                                                : NowPlaying::Status::Playing;
  now.duration = std::isfinite(state.duration) && state.duration > 0 ? state.duration : 0;
  return now;
}

void RemotePosition::tell(double position, double speed, double now) {
  position_ = position;
  speed_ = speed;
  since_ = now;
}

bool RemotePosition::isWrong(double position, double now) const {
  return std::fabs(position_ + (now - since_) * speed_ - position) > kNoticeableSeconds;
}

}  // namespace chobi::core
