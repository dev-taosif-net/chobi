// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>

#include "core/IPlayerEngine.h"

namespace chobi::core {

// What the desktop shows about Chobi next to its media buttons.
struct NowPlaying {
  // Stopped means that nothing is open. A video at its end is paused there.
  enum class Status { Stopped, Playing, Paused };

  Status status = Status::Stopped;
  std::uint64_t id = 0;  // another one for every video opened
  std::string title;     // from the file: anything can be in it
  double duration = 0;   // seconds, 0 when unknown
  double speed = 1;
  double volume = 100;  // 0..100
  bool hasNeighbours = false;  // it is in a folder, where next and previous can look
};

bool operator==(const NowPlaying& a, const NowPlaying& b);
inline bool operator!=(const NowPlaying& a, const NowPlaying& b) { return !(a == b); }

// What only the window knows about the video.
struct OpenVideo {
  std::uint64_t id = 0;
  std::string title;
  bool opening = false;  // the engine may still have the one before
  bool hasNeighbours = false;
};

NowPlaying nowPlaying(const PlaybackState& state, const OpenVideo& video);

// Remote controls are told a position only now and then and count on from there by themselves.
// This says when they need to hear a new one: after a seek or a jump, and also when playback fell
// behind, for example on a slow network.
class RemotePosition {
 public:
  // `now` is any steady clock in seconds. The position moves on by `speed`, 0 while paused.
  void tell(double position, double speed, double now);
  bool isWrong(double position, double now) const;

 private:
  double position_ = 0;
  double speed_ = 0;
  double since_ = 0;
};

}  // namespace chobi::core
