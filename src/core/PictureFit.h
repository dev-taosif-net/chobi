// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace chobi::core {

struct AspectRatio {
  double value;  // width / height; 0: as the file says
  const char* name;
};

// What can be forced on a picture that is stored with the wrong shape.
inline constexpr AspectRatio kAspectRatios[] = {{0, ""},          {4.0 / 3, "4:3"},
                                                {16.0 / 9, "16:9"}, {1.85, "1.85:1"},
                                                {21.0 / 9, "21:9"}, {2.35, "2.35:1"}};

// How a picture is placed in a window: fitted into it, or filling it with the edges cut off.
struct PictureFit {
  double aspect = 0;  // width / height of the whole picture, also of what is cut off; 0: unknown
  bool fill = false;
  double zoom = 1;
};

// How much to scale what was drawn for a window of `fromWidth` x `fromHeight` to stand in for a
// drawing at `toWidth` x `toHeight`. Usually exact; where it would show an edge that was cut off
// at the first size, it is as much larger as it takes to hide that.
double standInScale(const PictureFit& fit, double fromWidth, double fromHeight, double toWidth,
                    double toHeight);

}  // namespace chobi::core
