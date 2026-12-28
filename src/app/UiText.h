// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

namespace chobi {

// Switches the interface to the language of this setting ("en", "bn", or "" for the system's), now
// and for everything shown later. What is open already gets a QEvent::LanguageChange. The texts are
// in core/TextBangla.cpp, for tr() here and core::tr() alike, so no translation files are needed.
void applyUiLanguage(const QString& setting);

}  // namespace chobi
