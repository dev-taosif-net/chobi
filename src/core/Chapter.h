// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

namespace chobi::core {

struct Chapter {
  double start = 0;   // seconds
  std::string title;  // may be empty
};

}  // namespace chobi::core
