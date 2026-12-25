// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "core/Awake.h"

namespace chobi {

// Asks the operating system to keep the display or the computer on. The request ends with the
// process, so not even a crash leaves it behind.
class WakeLock {
 public:
  virtual ~WakeLock() = default;  // lets go

  // Replaces what was asked for before. Call it on the GUI thread; it never blocks, and a
  // system that can't do it is silently left alone.
  virtual void hold(core::Awake what) = 0;

  static std::unique_ptr<WakeLock> create();  // for this platform
};

}  // namespace chobi
