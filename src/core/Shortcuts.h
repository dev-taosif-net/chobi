// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "core/KeyMap.h"

namespace chobi::core {

// The list of shortcuts for people. test_shortcuts holds it against actionForKey().
struct Shortcut {
  std::vector<Action> actions;  // one line for "louder" and "quieter"
  const char* keys;             // several are separated by two spaces
  const char* text;             // English, for tr()
};

struct ShortcutGroup {
  const char* title;
  std::vector<Shortcut> shortcuts;
};

const std::vector<ShortcutGroup>& shortcutGroups();

}  // namespace chobi::core
