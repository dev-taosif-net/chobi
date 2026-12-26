// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include <QString>

namespace chobi {

// What to call a picture or clip from this video: the file's name, or for a stream its title or else the
// name in its address. Never the rest of an address, which may hold a password.
std::string screenshotTitle(const QString& location, bool isLocalFile, const QString& mediaTitle);

// Creates an empty file for a screenshot in `folder` ("": Chobi in the user's Pictures folder) and
// returns its path; "" if that doesn't work. Creating it settles the name at once, so nothing is
// ever overwritten: not by the next key press, not by a second Chobi. Reads and writes the disk:
// not for the UI thread.
QString createScreenshotFile(const QString& folder, const std::string& title, double seconds);

// The same for a clip; "": Chobi in the user's Videos folder.
QString createClipFile(const QString& folder, const std::string& title, double start, double end);

}  // namespace chobi
