// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <map>
#include <optional>
#include <set>

#include <QtTest>

#include "core/Shortcuts.h"
#include "core/TextTables.h"

using namespace chobi::core;

namespace {

struct Pressed {
  Key key;
  KeyModifiers modifiers;
};

// The key a cap in the list stands for.
std::optional<Pressed> keyOf(QString cap) {
  static const std::map<QString, Key> named = {
      {"Space", Key::Space},      {"Enter", Key::Enter},      {"Esc", Key::Escape},
      {"Backspace", Key::Backspace}, {QString::fromUtf8("←"), Key::Left},
      {QString::fromUtf8("→"), Key::Right}, {QString::fromUtf8("↑"), Key::Up},
      {QString::fromUtf8("↓"), Key::Down},  {QString::fromUtf8("−"), Key::Minus},
      {"+", Key::Plus},           {"[", Key::BracketLeft},    {"]", Key::BracketRight},
      {"\\", Key::Backslash},     {",", Key::Comma},          {".", Key::Period},
      {"?", Key::Question},       {"F1", Key::F1},            {"A", Key::A},
      {"C", Key::C},              {"D", Key::D},              {"F", Key::F},
      {"I", Key::I},              {"J", Key::J},              {"K", Key::K},
      {"L", Key::L},              {"M", Key::M},              {"N", Key::N},
      {"O", Key::O},              {"P", Key::P},              {"Q", Key::Q},
      {"R", Key::R},              {"S", Key::S},              {"T", Key::T},
      {"U", Key::U},              {"V", Key::V},              {"W", Key::W},
      {"X", Key::X},              {"Z", Key::Z}};
  Pressed out{};
  if (cap.startsWith("Ctrl+")) out.modifiers.ctrl = true;
  if (cap.startsWith("Shift+")) out.modifiers.shift = true;
  if (out.modifiers.ctrl || out.modifiers.shift) cap = cap.section('+', 1);
  const auto it = named.find(cap);
  if (it == named.end()) return std::nullopt;
  out.key = it->second;
  return out;
}

}  // namespace

class ShortcutsTest : public QObject {
  Q_OBJECT

 private slots:
  // Every key in the list does what the list says, and every line has a key for each of its parts.
  void theListIsTrue() {
    for (const ShortcutGroup& group : shortcutGroups()) {
      for (const Shortcut& s : group.shortcuts) {
        std::set<Action> reached;
        for (const QString& cap : QString::fromUtf8(s.keys).split("  ")) {
          const auto pressed = keyOf(cap);
          QVERIFY2(pressed, qPrintable(cap));
          const Action action = actionForKey(pressed->key, pressed->modifiers);
          QVERIFY2(std::count(s.actions.begin(), s.actions.end(), action) == 1, s.text);
          reached.insert(action);
        }
        QVERIFY2(reached.size() == s.actions.size(), s.text);
      }
    }
  }

  // A new shortcut belongs into the list.
  void nothingIsLeftOut() {
    std::set<Action> listed;
    for (const ShortcutGroup& group : shortcutGroups()) {
      for (const Shortcut& s : group.shortcuts) listed.insert(s.actions.begin(), s.actions.end());
    }
    for (int key = 0; key < 100; ++key) {
      if (isMediaKey(static_cast<Key>(key))) continue;  // they say it themselves
      for (const KeyModifiers m : {KeyModifiers{}, KeyModifiers{true, false, false, false},
                                   KeyModifiers{false, true, false, false}}) {
        const Action action = actionForKey(static_cast<Key>(key), m);
        QVERIFY2(action == Action::None || listed.count(action) == 1,
                 qPrintable(QString("key %1 does something the list doesn't tell").arg(key)));
      }
    }
  }

  // tr() is called with a variable here, so test_text can't see these.
  void inBanglaToo() {
    for (const ShortcutGroup& group : shortcutGroups()) {
      QVERIFY2(!banglaText(group.title).empty(), group.title);
      for (const Shortcut& s : group.shortcuts) QVERIFY2(!banglaText(s.text).empty(), s.text);
    }
  }
};

QTEST_APPLESS_MAIN(ShortcutsTest)
#include "test_shortcuts.moc"
