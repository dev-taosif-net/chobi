// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

namespace chobi::core {

// "Movie 00-12-34.png" for `title` (UTF-8, anything a file, stream or web address may be called)
// at `seconds`; from the second `attempt` on "Movie 00-12-34 (2).png". Always a valid file name on
// Windows and Linux, never a path.
std::string screenshotFileName(std::string_view title, double seconds, int attempt = 1);

}  // namespace chobi::core
