// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QThreadPool>

#include "app/Background.h"

// Everything the window started on other threads is done; results may still be on their way.
inline void waitForBackground() {
  chobi::background::lookups().waitForDone();
  chobi::background::pictures().waitForDone();
  chobi::background::saves().waitForDone();
  chobi::background::checks().waitForDone();
}
