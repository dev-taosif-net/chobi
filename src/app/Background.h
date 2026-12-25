// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class QThreadPool;

namespace chobi::background {

// Settings and saved positions are written here, one after another: with several threads an older
// value could overwrite a newer one. Quitting waits for these.
QThreadPool& saves();

// Reading folders and looking for files. On a drive that is offline that can take a minute, so
// nothing on the UI thread may ever wait for these.
QThreadPool& lookups();

// Looking whether videos of earlier days are still there. Apart from the lookups, because every
// thread may get stuck on a drive that is offline, and opening a video must not queue behind that.
QThreadPool& checks();

// Making room for screenshots, for the same reason.
QThreadPool& pictures();

}  // namespace chobi::background
