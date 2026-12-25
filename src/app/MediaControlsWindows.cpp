// SPDX-License-Identifier: GPL-3.0-or-later
#include <utility>

#include <QElapsedTimer>

#include "app/MediaControls.h"
#include "app/SystemMediaWindows.h"

namespace chobi {
namespace {

using core::Action;
using Event = SystemMedia::Event;
using Status = core::NowPlaying::Status;

// Windows doesn't count on by itself; Microsoft asks for the position about this often.
constexpr qint64 kPositionIntervalMs = 5000;

class WindowsMediaControls final : public MediaControls {
 public:
  // The events arrive on Windows' threads. Those still queued when this object goes are dropped.
  WindowsMediaControls()
      : system_([this](const Event& event) {
          QMetaObject::invokeMethod(this, [this, event] { onEvent(event); }, Qt::QueuedConnection);
        }) {}

  void show(const core::NowPlaying& now) override {
    core::NowPlaying before = now;
    std::swap(before, now_);
    if (now.id != before.id) position_ = 0;
    before.volume = now.volume;  // not shown
    if (before != now) push();
  }

  void setPosition(double seconds, bool jumped) override {
    const bool due = !pushed_.isValid() || pushed_.elapsed() >= kPositionIntervalMs;
    const bool changed = seconds != position_;
    position_ = seconds;
    if (changed && (jumped || due || now_.status != Status::Playing)) push();
  }

  // Windows sends a media key to the window with the focus and, if that is Qt's, to the media
  // controls as well.
  bool takesKeys() const override { return system_.active(); }

 private:
  void push() {
    SystemMedia::State state;
    state.open = now_.status != Status::Stopped;
    state.playing = now_.status == Status::Playing;
    state.canSkip = now_.hasNeighbours;
    state.enabled = state.open || state.canSkip;
    state.title = QString::fromStdString(now_.title).toStdWString();
    state.position = position_;
    state.duration = now_.duration;
    state.rate = now_.speed;
    system_.update(state);
    pushed_.start();
  }

  void onEvent(const Event& event) {
    switch (event.kind) {
      case Event::Kind::Play: emit triggered(Action::Play); break;
      case Event::Kind::Pause: emit triggered(Action::Pause); break;
      case Event::Kind::Stop: emit triggered(Action::Stop); break;
      case Event::Kind::Next: emit triggered(Action::NextFile); break;
      case Event::Kind::Previous: emit triggered(Action::PreviousFile); break;
      case Event::Kind::Seek: emit seekToRequested(event.seconds); break;
    }
  }

  core::NowPlaying now_;
  double position_ = 0;
  QElapsedTimer pushed_;
  SystemMedia system_;  // last: goes first, and with it the thread that calls back
};

}  // namespace

std::unique_ptr<MediaControls> MediaControls::create() {
  return std::make_unique<WindowsMediaControls>();
}

}  // namespace chobi
