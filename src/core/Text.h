// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <initializer_list>
#include <string>
#include <string_view>

namespace chobi::core {

// The interface's languages. The text in the code is English; the others are in tables, looked up
// by that text (see TextBangla.cpp). The Qt part of the program uses the same tables: UiText.h.
enum class UiLanguage { English, Bangla };

void setUiLanguage(UiLanguage language);  // any thread
UiLanguage uiLanguage();

// What `english` is in the language now set; "" if it is English or there is no translation. What
// follows a tab, the shortcut in a menu, is left out of the search and comes back unchanged.
std::string translation(std::string_view english);

// The same, but `english` itself where there is none, and with %1, %2... filled in.
std::string tr(std::string_view english, std::initializer_list<std::string_view> values = {});

// The language for a setting ("en", "bn"), or with "" for the system's, first choice first.
UiLanguage uiLanguageFor(std::string_view setting, std::string_view systemLanguage);

}  // namespace chobi::core
