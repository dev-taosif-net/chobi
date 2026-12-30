// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QIcon>

namespace chobi {

enum class Glyph {
  Play,
  Pause,
  Volume,
  Muted,
  AudioTrack,
  Subtitles,
  Chapters,
  Repeat,
  Fullscreen,
  ExitFullscreen,
  Settings,
  Minimize,
  Close,
  Folder,
  AddSubtitle,
  Speed,
  Update,
  Alert,
  Check,
  Chevron,
  Next,
  Previous,
  Plus,
  Minus,
  Reset,
  Picture,
  Screenshot,
  Clip,
  OnTop,
  MiniPlayer,
  Queue,
  Sleep,
  Keyboard,
};

// Every icon in the window, drawn with QPainter at whatever size and pixel ratio it is shown at.
// One consistent set that stays sharp on any display and readable on dark glass whatever the
// desktop's icon theme, with no image files or SVG plugin. Disabled icons are drawn at reduced
// opacity; `selected` is the colour for QIcon::Selected (default: the same as `color`).
QIcon glyphIcon(Glyph glyph, const QColor& color, const QColor& selected = QColor());

}  // namespace chobi
