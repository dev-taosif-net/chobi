// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include <QObject>
#include <QString>

#include "core/KeyMap.h"
#include "core/NowPlaying.h"

namespace chobi {

// The desktop's media controls: the play, pause, next and previous keys of keyboards and
// headphones, which work without focus, and the panel that shows what is playing.
class MediaControls : public QObject {
  Q_OBJECT

 public:
  // Call these on the GUI thread. They never block, and a system without media controls is
  // silently left alone.
  virtual void show(const core::NowPlaying& now) = 0;  // only what changed is passed on
  // Every position as it comes. `jumped`: not where the desktop would expect it by now.
  virtual void setPosition(double seconds, bool jumped) = 0;

  // Whether a media key pressed while the window has the focus arrives here as well.
  virtual bool takesKeys() const { return false; }

  static std::unique_ptr<MediaControls> create();  // for this platform

 signals:  // on the GUI thread
  void triggered(core::Action action);
  void seekByRequested(double seconds);
  void seekToRequested(double seconds);
  void volumeRequested(double volume);  // 0..100
  void speedRequested(double speed);
  void openRequested(const QString& location);
  void raiseRequested();
};

}  // namespace chobi
