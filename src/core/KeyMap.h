// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace chobi::core {

enum class Key {
  Unknown,
  Left,
  Right,
  Up,
  Down,
  Space,
  Enter,
  Escape,
  Backspace,
  Plus,  // also '=', the same key without Shift on many layouts
  Minus,
  A,
  F,
  M,
  N,
  O,
  P,
  Q,
  S,
  PageUp,
  PageDown,
  X,
  Z,
};

struct KeyModifiers {
  bool ctrl = false;
  bool shift = false;
  bool alt = false;
  bool meta = false;
};

enum class Action {
  None,
  SeekForward,
  SeekBackward,
  VolumeUp,
  VolumeDown,
  TogglePause,
  PauseAndMinimize,
  ToggleFullscreen,
  ToggleMute,
  ToggleSubtitles,
  SubtitlesEarlier,
  SubtitlesLater,
  SubtitlesBigger,
  SubtitlesSmaller,
  CycleAudioTrack,
  OpenFile,
  NextFile,
  PreviousFile,
  Quit,
};

// The shortcut table from the product spec. Unlisted modifier combinations map to None so
// that e.g. Shift+F or Alt+Left never trigger an action by accident. Shift is ignored for + and -:
// whether typing them needs it depends on the keyboard layout.
Action actionForKey(Key key, KeyModifiers modifiers);

const char* actionName(Action action);

}  // namespace chobi::core
