// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/MiniPlayer.h"

#include <algorithm>
#include <cmath>

namespace chobi::core {
namespace {

constexpr int kGap = 16;  // to the edges of the screen

// As a 16:9 window: a quarter of the screen's width, within reason.
constexpr double kNormalAspect = 16.0 / 9;
constexpr double kMinNormalWidth = 320, kMaxNormalWidth = 480;

// Of this shape with this many pixels. Stranger shapes get black bars instead of a sliver.
void setSize(Box* box, double aspect, double pixels, const Box& area) {
  aspect = aspect > 0 && std::isfinite(aspect) ? std::clamp(aspect, 0.45, 3.0) : kNormalAspect;
  double width = std::sqrt(pixels * aspect);
  width = std::min({width, area.width - 2.0 * kGap, (area.height - 2.0 * kGap) * aspect});
  width = std::max({width, double(kMiniMinWidth), kMiniMinHeight * aspect});
  box->width = static_cast<int>(std::lround(width));
  box->height = std::max(kMiniMinHeight, static_cast<int>(std::lround(width / aspect)));
}

}  // namespace

Box miniPlayerPlace(const Box& area, double aspect) {
  const double normal = std::clamp(area.width / 4.0, kMinNormalWidth, kMaxNormalWidth);
  Box box;
  setSize(&box, aspect, normal * normal / kNormalAspect, area);
  box.x = area.x + area.width - kGap - box.width;
  box.y = area.y + area.height - kGap - box.height;
  return movedInto(box, area);
}

Box miniPlayerReshaped(const Box& window, const Box& area, double aspect) {
  Box box = window;
  setSize(&box, aspect, double(window.width) * window.height, area);
  if (2 * window.x + window.width > 2 * area.x + area.width) box.x += window.width - box.width;
  if (2 * window.y + window.height > 2 * area.y + area.height) box.y += window.height - box.height;
  return movedInto(box, area);
}

Box movedInto(const Box& window, const Box& area) {
  Box box = window;
  box.width = std::min(box.width, area.width);
  box.height = std::min(box.height, area.height);
  box.x = std::clamp(box.x, area.x, area.x + area.width - box.width);
  box.y = std::clamp(box.y, area.y, area.y + area.height - box.height);
  return box;
}

}  // namespace chobi::core
