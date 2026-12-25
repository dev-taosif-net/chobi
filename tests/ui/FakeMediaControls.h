// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "app/MediaControls.h"

// Records what the desktop would be told. Emit its signals to press the desktop's buttons.
class FakeMediaControls final : public chobi::MediaControls {
 public:
  std::vector<chobi::core::NowPlaying> shown;
  std::vector<double> jumps;
  double position = 0;
  bool keys = false;

  chobi::core::NowPlaying now() const {
    return shown.empty() ? chobi::core::NowPlaying{} : shown.back();
  }

  void show(const chobi::core::NowPlaying& now) override { shown.push_back(now); }
  void setPosition(double seconds, bool jumped) override {
    position = seconds;
    if (jumped) jumps.push_back(seconds);
  }
  bool takesKeys() const override { return keys; }
};
