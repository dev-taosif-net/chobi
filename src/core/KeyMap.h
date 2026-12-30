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
  BracketLeft,
  BracketRight,
  Backslash,
  Comma,
  Period,
  Question,
  F1,
  A,
  C,
  D,
  F,
  I,
  J,
  K,
  L,
  M,
  N,
  O,
  P,
  Q,
  R,
  S,
  T,
  U,
  V,
  W,
  PageUp,
  PageDown,
  X,
  Z,
  // On keyboards and headphones.
  MediaPlayPause,
  MediaPause,
  MediaStop,
  MediaNext,
  MediaPrevious,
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
  AudioEarlier,
  AudioLater,
  NextSubtitleLine,
  PreviousSubtitleLine,
  RepeatSubtitleLine,
  CycleAudioTrack,
  OpenFile,
  NextFile,
  PreviousFile,
  NextChapter,
  PreviousChapter,
  LoopSection,  // A, then B, then off
  Slower,
  Faster,
  NormalSpeed,
  NextFrame,  // both pause first
  PreviousFrame,
  ToggleNightMode,
  ToggleFillScreen,
  TakeScreenshot,
  SaveClip,  // the section set with LoopSection, as a video of its own
  ToggleAlwaysOnTop,
  ToggleMiniPlayer,
  ShowQueue,
  ShowShortcuts,
  Play,  // unlike TogglePause, leaves a video that plays alone
  Pause,
  Stop,  // back to the start, paused; the video stays open
  Quit,
};

// The shortcut table from the product spec. Unlisted modifier combinations map to None so
// that e.g. Shift+F or Alt+Left never trigger an action by accident. Shift is ignored for +, -
// and ?: whether typing them needs it depends on the keyboard layout.
Action actionForKey(Key key, KeyModifiers modifiers);

bool isMediaKey(Key key);

// The key at a place of the keyboard, whatever the layout writes there: the one a US keyboard has.
// The numbers are those of Linux (evdev), which are also the scan codes of Windows.
Key keyAtPlace(unsigned code);

const char* actionName(Action action);

}  // namespace chobi::core
