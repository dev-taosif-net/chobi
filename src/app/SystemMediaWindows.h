// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace chobi {

// Windows' SystemMediaTransportControls: the media keys and the panel next to the volume.
// Free of Qt, so it can be compiled and tried without it.
//
// Everything happens on a thread of its own, with its own invisible window: Windows needs a while
// for the first call and answers the others from another process. Where Windows can't do it (a
// server, no media features), nothing happens.
class SystemMedia {
 public:
  struct State {
    bool enabled = false;  // false: gone from the panel, and the keys go to other programs
    bool open = false;     // play, pause, stop and seeking have something to act on
    bool playing = false;
    bool canSkip = false;
    std::wstring title;
    double position = 0;  // seconds
    double duration = 0;  // 0 when unknown
    double rate = 1;
  };

  struct Event {
    enum class Kind { Play, Pause, Stop, Next, Previous, Seek };
    Kind kind;
    double seconds = 0;  // Seek: where to
  };

  // `notify` is called on any thread, but never once the destructor has returned.
  explicit SystemMedia(std::function<void(const Event&)> notify);
  ~SystemMedia();
  SystemMedia(const SystemMedia&) = delete;
  SystemMedia& operator=(const SystemMedia&) = delete;

  void update(const State& state);

  // Whether Windows now sends the media keys here (or to the player it finds more important).
  bool active() const { return active_; }

  // Windows' own objects keep it for as long as they like.
  struct Listener {
    std::mutex mutex;
    std::function<void(const Event&)> notify;
    void send(const Event& event);
  };

 private:
  void run();

  std::shared_ptr<Listener> listener_;
  std::thread thread_;
  void* wake_ = nullptr;  // event handle
  std::atomic<bool> active_{false};

  std::mutex mutex_;  // for the two below
  std::optional<State> pending_;
  bool quit_ = false;
};

}  // namespace chobi
