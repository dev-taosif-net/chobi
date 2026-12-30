// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Shortcuts.h"

namespace chobi::core {

const std::vector<ShortcutGroup>& shortcutGroups() {
  using A = Action;
  static const std::vector<ShortcutGroup> groups = {
      {"Playback",
       {{{A::TogglePause}, "Space", "Play / pause"},
        {{A::SeekBackward, A::SeekForward}, "←  →", "5 seconds back / forward"},
        {{A::PreviousChapter, A::NextChapter}, "Ctrl+←  Ctrl+→", "Previous / next chapter"},
        {{A::PreviousFrame, A::NextFrame}, ",  .", "Previous / next frame"},
        {{A::Slower, A::Faster}, "[  ]", "Slower / faster"},
        {{A::NormalSpeed}, "\\", "Normal speed"},
        {{A::LoopSection}, "L", "Repeat a section: start, end, off"},
        {{A::PreviousFile, A::NextFile}, "P  N", "Previous / next video"},
        {{A::ShowQueue}, "U", "Queue"},
        {{A::OpenFile}, "O  Ctrl+O", "Open a file"}}},
      {"Subtitles",
       {{{A::ToggleSubtitles}, "S", "Subtitles on / off"},
        {{A::PreviousSubtitleLine, A::NextSubtitleLine},
         "Shift+←  Shift+→",
         "Previous / next subtitle line"},
        {{A::RepeatSubtitleLine}, "R", "Repeat this subtitle line"},
        {{A::SubtitlesEarlier, A::SubtitlesLater}, "Z  X", "Subtitles earlier / later"},
        {{A::SubtitlesSmaller, A::SubtitlesBigger}, "−  +", "Subtitles smaller / bigger"}}},
      {"Sound",
       {{{A::VolumeDown, A::VolumeUp}, "↓  ↑", "Quieter / louder"},
        {{A::ToggleMute}, "M", "Sound on / off"},
        {{A::CycleAudioTrack}, "A", "Next audio track"},
        {{A::AudioEarlier, A::AudioLater}, "J  K", "Sound earlier / later"},
        {{A::ToggleNightMode}, "D", "Night mode"}}},
      {"Picture and window",
       {{{A::ToggleFullscreen}, "F  Enter", "Fullscreen"},
        {{A::ToggleFillScreen}, "W", "Fill screen"},
        {{A::TakeScreenshot}, "C", "Screenshot"},
        {{A::SaveClip}, "V", "Save the repeated section as a clip"},
        {{A::ToggleMiniPlayer}, "I", "Mini player"},
        {{A::ToggleAlwaysOnTop}, "T", "Always on top"},
        {{A::PauseAndMinimize}, "Backspace", "Pause and minimize"},
        {{A::ShowShortcuts}, "?  F1", "This list"},
        {{A::Quit}, "Esc  Ctrl+Q", "Quit"}}}};
  return groups;
}

}  // namespace chobi::core
