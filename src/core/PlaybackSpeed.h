// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

namespace chobi::core {

// The speeds in the menu, slowest first. The keys go through the same ones.
inline constexpr double kPlaybackSpeeds[] = {0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0};

// The nearest of them that is slower or faster than `speed`; at the end of the list, the last one.
double slowerSpeed(double speed);
double fasterSpeed(double speed);

std::string speedText(double speed);  // "1.25×"

}  // namespace chobi::core
