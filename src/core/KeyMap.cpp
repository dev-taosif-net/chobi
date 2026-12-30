// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/KeyMap.h"

namespace chobi::core {

Action actionForKey(Key key, KeyModifiers m) {
  if (key == Key::Plus || key == Key::Minus || key == Key::Question) m.shift = false;
  const bool none = !m.ctrl && !m.shift && !m.alt && !m.meta;
  const bool ctrlOnly = m.ctrl && !m.shift && !m.alt && !m.meta;
  const bool shiftOnly = m.shift && !m.ctrl && !m.alt && !m.meta;

  if (ctrlOnly) {
    switch (key) {
      case Key::O: return Action::OpenFile;
      case Key::Q: return Action::Quit;
      case Key::Right: return Action::NextChapter;
      case Key::Left: return Action::PreviousChapter;
      default: return Action::None;
    }
  }
  if (shiftOnly) {
    switch (key) {
      case Key::Right:
        return Action::NextSubtitleLine;
      case Key::Left:
        return Action::PreviousSubtitleLine;
      default:
        return Action::None;
    }
  }
  if (!none) return Action::None;

  switch (key) {
    case Key::Right: return Action::SeekForward;
    case Key::Left: return Action::SeekBackward;
    case Key::Up: return Action::VolumeUp;
    case Key::Down: return Action::VolumeDown;
    case Key::Space: return Action::TogglePause;
    case Key::Escape: return Action::Quit;
    case Key::Backspace: return Action::PauseAndMinimize;
    case Key::F:
    case Key::Enter: return Action::ToggleFullscreen;
    case Key::M: return Action::ToggleMute;
    case Key::S: return Action::ToggleSubtitles;
    case Key::Z: return Action::SubtitlesEarlier;
    case Key::X: return Action::SubtitlesLater;
    case Key::Plus: return Action::SubtitlesBigger;
    case Key::Minus: return Action::SubtitlesSmaller;
    case Key::J: return Action::AudioEarlier;
    case Key::K: return Action::AudioLater;
    case Key::R:
      return Action::RepeatSubtitleLine;
    case Key::A: return Action::CycleAudioTrack;
    case Key::O: return Action::OpenFile;
    case Key::N:
    case Key::PageDown: return Action::NextFile;
    case Key::P:
    case Key::PageUp: return Action::PreviousFile;
    case Key::L: return Action::LoopSection;
    case Key::BracketLeft: return Action::Slower;
    case Key::BracketRight: return Action::Faster;
    case Key::Backslash: return Action::NormalSpeed;
    case Key::Period: return Action::NextFrame;
    case Key::Comma: return Action::PreviousFrame;
    case Key::D: return Action::ToggleNightMode;
    case Key::W: return Action::ToggleFillScreen;
    case Key::C: return Action::TakeScreenshot;
    case Key::V: return Action::SaveClip;
    case Key::T: return Action::ToggleAlwaysOnTop;
    case Key::I: return Action::ToggleMiniPlayer;
    case Key::U:
      return Action::ShowQueue;
    case Key::Question:
    case Key::F1:
      return Action::ShowShortcuts;
    case Key::MediaPlayPause: return Action::TogglePause;
    case Key::MediaPause: return Action::Pause;
    case Key::MediaStop: return Action::Stop;
    case Key::MediaNext: return Action::NextFile;
    case Key::MediaPrevious: return Action::PreviousFile;
    case Key::Q:
    case Key::Unknown: return Action::None;
  }
  return Action::None;
}

Key keyAtPlace(unsigned code) {
  switch (code) {
    case 12: return Key::Minus;
    case 13: return Key::Plus;
    case 16: return Key::Q;
    case 17: return Key::W;
    case 19:
      return Key::R;
    case 20: return Key::T;
    case 22:
      return Key::U;
    case 23: return Key::I;
    case 24: return Key::O;
    case 25: return Key::P;
    case 26: return Key::BracketLeft;
    case 27: return Key::BracketRight;
    case 30: return Key::A;
    case 31: return Key::S;
    case 32: return Key::D;
    case 33: return Key::F;
    case 36: return Key::J;
    case 37: return Key::K;
    case 38: return Key::L;
    case 43: return Key::Backslash;
    case 44: return Key::Z;
    case 45: return Key::X;
    case 46: return Key::C;
    case 47: return Key::V;
    case 49: return Key::N;
    case 50: return Key::M;
    case 51: return Key::Comma;
    case 52: return Key::Period;
    default: return Key::Unknown;
  }
}

bool isMediaKey(Key key) {
  switch (key) {
    case Key::MediaPlayPause:
    case Key::MediaPause:
    case Key::MediaStop:
    case Key::MediaNext:
    case Key::MediaPrevious: return true;
    default: return false;
  }
}

const char* actionName(Action action) {
  switch (action) {
    case Action::None: return "None";
    case Action::SeekForward: return "SeekForward";
    case Action::SeekBackward: return "SeekBackward";
    case Action::VolumeUp: return "VolumeUp";
    case Action::VolumeDown: return "VolumeDown";
    case Action::TogglePause: return "TogglePause";
    case Action::PauseAndMinimize: return "PauseAndMinimize";
    case Action::ToggleFullscreen: return "ToggleFullscreen";
    case Action::ToggleMute: return "ToggleMute";
    case Action::ToggleSubtitles: return "ToggleSubtitles";
    case Action::SubtitlesEarlier: return "SubtitlesEarlier";
    case Action::SubtitlesLater: return "SubtitlesLater";
    case Action::SubtitlesBigger: return "SubtitlesBigger";
    case Action::SubtitlesSmaller: return "SubtitlesSmaller";
    case Action::AudioEarlier: return "AudioEarlier";
    case Action::AudioLater: return "AudioLater";
    case Action::NextSubtitleLine:
      return "NextSubtitleLine";
    case Action::PreviousSubtitleLine:
      return "PreviousSubtitleLine";
    case Action::RepeatSubtitleLine:
      return "RepeatSubtitleLine";
    case Action::CycleAudioTrack: return "CycleAudioTrack";
    case Action::OpenFile: return "OpenFile";
    case Action::NextFile: return "NextFile";
    case Action::PreviousFile: return "PreviousFile";
    case Action::NextChapter: return "NextChapter";
    case Action::PreviousChapter: return "PreviousChapter";
    case Action::LoopSection: return "LoopSection";
    case Action::Slower: return "Slower";
    case Action::Faster: return "Faster";
    case Action::NormalSpeed: return "NormalSpeed";
    case Action::NextFrame: return "NextFrame";
    case Action::PreviousFrame: return "PreviousFrame";
    case Action::ToggleNightMode: return "ToggleNightMode";
    case Action::ToggleFillScreen: return "ToggleFillScreen";
    case Action::TakeScreenshot: return "TakeScreenshot";
    case Action::SaveClip: return "SaveClip";
    case Action::ToggleAlwaysOnTop: return "ToggleAlwaysOnTop";
    case Action::ToggleMiniPlayer: return "ToggleMiniPlayer";
    case Action::ShowQueue:
      return "ShowQueue";
    case Action::ShowShortcuts:
      return "ShowShortcuts";
    case Action::Play: return "Play";
    case Action::Pause: return "Pause";
    case Action::Stop: return "Stop";
    case Action::Quit: return "Quit";
  }
  return "?";
}

}  // namespace chobi::core
