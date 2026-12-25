// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <functional>
#include <optional>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>

#include "app/WakeLock.h"

namespace chobi {

// Asks the desktop over D-Bus. Every service it uses forgets a request when the program that
// made it leaves the bus.
class LinuxWakeLock final : public QObject, public WakeLock {
  Q_OBJECT

 public:
  using Connect = std::function<QDBusConnection()>;

  // `connect` runs on the thread pool, the first time something is to be kept awake.
  explicit LinuxWakeLock(Connect connect = &QDBusConnection::sessionBus);
  ~LinuxWakeLock() override;

  void hold(core::Awake what) override;

 private:
  struct Held {
    core::Awake what;
    QDBusMessage release;
  };

  void update();
  void connectToBus();
  void request(core::Awake what, std::size_t service);

  Connect connect_;
  std::optional<QDBusConnection> bus_;
  core::Awake wanted_ = core::Awake::No;
  std::optional<Held> held_;
  bool connecting_ = false;
  bool requesting_ = false;
};

}  // namespace chobi
