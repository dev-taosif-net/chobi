// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include <QString>

namespace chobi {

// Many older Bangla subtitles only make sense in the Bijoy fonts (see core/Bijoy.h). Returns the
// path of a copy in Unicode, which is kept until Chobi closes, or "" if the file is good as it is.
// `language` is what is known about it, "" for nothing: only what may be Bangla is looked into.
// Reads the file, so for worker threads.
QString unicodeCopy(const QString& subtitle, const std::string& language);

}  // namespace chobi
