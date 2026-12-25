// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/PlaybackSpeed.h"

#include <cstdio>
#include <iterator>

namespace chobi::core {
namespace {

constexpr double kEpsilon = 1e-3;  // the engine may report 1.75 as 1.7500001

}  // namespace

double slowerSpeed(double speed) {
  double found = kPlaybackSpeeds[0];
  for (double s : kPlaybackSpeeds) {
    if (s < speed - kEpsilon) found = s;
  }
  return found;
}

double fasterSpeed(double speed) {
  for (double s : kPlaybackSpeeds) {
    if (s > speed + kEpsilon) return s;
  }
  return *std::rbegin(kPlaybackSpeeds);
}

std::string speedText(double speed) {
  char text[32];
  std::snprintf(text, sizeof text, "%.3g×", speed);
  return text;
}

}  // namespace chobi::core
