// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/WakeLock.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace chobi {
namespace {

// The state belongs to the calling thread, which here is always the GUI thread. Windows drops
// it when that thread ends.
class WindowsWakeLock final : public WakeLock {
 public:
  ~WindowsWakeLock() override { hold(core::Awake::No); }

  void hold(core::Awake what) override {
    EXECUTION_STATE state = ES_CONTINUOUS;
    if (what != core::Awake::No) state |= ES_SYSTEM_REQUIRED;
    if (what == core::Awake::Display) state |= ES_DISPLAY_REQUIRED;
    SetThreadExecutionState(state);
  }
};

}  // namespace

std::unique_ptr<WakeLock> WakeLock::create() { return std::make_unique<WindowsWakeLock>(); }

}  // namespace chobi
