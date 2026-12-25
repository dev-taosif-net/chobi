// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/PictureFit.h"

#include <algorithm>

namespace chobi::core {

double standInScale(const PictureFit& fit, double fromWidth, double fromHeight, double toWidth,
                    double toHeight) {
  if (fromWidth <= 0 || fromHeight <= 0) return 1;
  const double aspect = fit.aspect > 0 ? fit.aspect : fromWidth / fromHeight;
  // Width of the whole picture, whether it fits into the window or not.
  const auto wholeWidth = [&](double width, double height) {
    const double other = height * aspect;
    return (fit.fill ? std::max(width, other) : std::min(width, other)) * fit.zoom;
  };
  const double from = wholeWidth(fromWidth, fromHeight), to = wholeWidth(toWidth, toHeight);
  if (from <= 0) return 1;
  return std::max({to / from, std::min(to, toWidth) / std::min(from, fromWidth),
                   std::min(to / aspect, toHeight) / std::min(from / aspect, fromHeight)});
}

}  // namespace chobi::core
