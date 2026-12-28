// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Text.h"

#include <atomic>

#include "core/Language.h"
#include "core/TextTables.h"

namespace chobi::core {
namespace {

std::atomic<UiLanguage> current{UiLanguage::English};

}  // namespace

void setUiLanguage(UiLanguage language) { current = language; }

UiLanguage uiLanguage() { return current; }

std::string translation(std::string_view english) {
  if (current != UiLanguage::Bangla) return {};
  const std::size_t tab = english.find('\t');
  std::string out(banglaText(english.substr(0, tab)));
  if (!out.empty() && tab != std::string_view::npos) out += english.substr(tab);
  return out;
}

std::string tr(std::string_view english, std::initializer_list<std::string_view> values) {
  std::string pattern = translation(english);
  if (pattern.empty()) pattern = english;
  if (values.size() == 0) return pattern;
  std::string out;
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    // In one go, so that a "%1" in a value stays what it is.
    const std::size_t n = pattern[i] == '%' && i + 1 < pattern.size()
                              ? static_cast<std::size_t>(pattern[i + 1] - '1')
                              : values.size();
    if (n < values.size()) {
      out += values.begin()[n];
      ++i;
    } else {
      out += pattern[i];
    }
  }
  return out;
}

UiLanguage uiLanguageFor(std::string_view setting, std::string_view systemLanguage) {
  return sameLanguage(setting.empty() ? systemLanguage : setting, "bn") ? UiLanguage::Bangla
                                                                        : UiLanguage::English;
}

}  // namespace chobi::core
