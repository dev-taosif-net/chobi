// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

namespace chobi {

// Opening the speakers can take a quarter of a second when the sound card is asleep, and mpv shows
// no picture until that is done. While the window is still being built, this wakes the sound card
// in the background, so the first video starts sooner. It plays nothing, and does nothing on Linux,
// where the sound server keeps the card open.
//
// Nothing ever waits for it: if waking the card fails or hangs, mpv just opens the card as before.
class AudioWarmUp {
 public:
  AudioWarmUp() = default;
  ~AudioWarmUp() { release(); }
  AudioWarmUp(const AudioWarmUp&) = delete;
  AudioWarmUp& operator=(const AudioWarmUp&) = delete;

  void start();
  // mpv has the sound card open now (or won't need it): let go of it.
  void release();

 private:
  struct State;
  std::shared_ptr<State> state_;
};

}  // namespace chobi
