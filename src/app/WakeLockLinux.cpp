// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/WakeLockLinux.h"

#include <iterator>
#include <utility>

#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QPointer>
#include <QThreadPool>
#include <QVariantMap>

namespace chobi {
namespace {

using core::Awake;

enum class Api { ScreenSaver, SessionManager, PowerManagement, Portal };

struct Service {
  Api api;
  const char* name;
  const char* path;
  const char* interface;
};

// Tried in this order until one accepts.
constexpr Service kServices[] = {
    // GNOME, KDE Plasma and most others, on Wayland and X11. Keeps the display on.
    {Api::ScreenSaver, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
     "org.freedesktop.ScreenSaver"},
    // GNOME and its relatives (Cinnamon, MATE). Can also block only sleep.
    {Api::SessionManager, "org.gnome.SessionManager", "/org/gnome/SessionManager",
     "org.gnome.SessionManager"},
    // KDE Plasma and Xfce. Plasma blocks only sleep with it.
    {Api::PowerManagement, "org.freedesktop.PowerManagement",
     "/org/freedesktop/PowerManagement/Inhibit", "org.freedesktop.PowerManagement.Inhibit"},
    // Inside a sandbox, which hides the services above.
    {Api::Portal, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
     "org.freedesktop.portal.Inhibit"},
};

// The same numbers in org.gnome.SessionManager and in the portal. An idle session is what
// makes the desktop turn off the display and then go to sleep, so blocking "idle" stops both.
constexpr uint kSuspend = 4;
constexpr uint kIdle = 8;

QDBusMessage call(const Service& service, const QString& path, const char* interface,
                  const char* method) {
  QDBusMessage message =
      QDBusMessage::createMethodCall(QLatin1String(service.name), path, QLatin1String(interface),
                                     QLatin1String(method));
  // Don't start another desktop's service that merely happens to be installed. The portal is
  // meant to be started on demand.
  message.setAutoStartService(service.api == Api::Portal);
  return message;
}

QDBusMessage inhibitCall(const Service& service, Awake what, const QString& reason) {
  const QString app = QStringLiteral("Chobi");
  const uint flags = what == Awake::Display ? kIdle : kSuspend;
  QDBusMessage message =
      call(service, QLatin1String(service.path), service.interface, "Inhibit");
  switch (service.api) {
    case Api::ScreenSaver:
    case Api::PowerManagement:
      message << app << reason;
      break;
    case Api::SessionManager:
      message << app << uint{0} << reason << flags;  // 0: no X11 window
      break;
    case Api::Portal:
      message << QString() << flags << QVariantMap{{QStringLiteral("reason"), reason}};
      break;
  }
  return message;
}

// `token` is what Inhibit answered: a cookie, or the portal's request object.
QDBusMessage releaseCall(const Service& service, const QVariant& token) {
  if (service.api == Api::Portal) {
    return call(service, token.value<QDBusObjectPath>().path(), "org.freedesktop.portal.Request",
                "Close");
  }
  QDBusMessage message =
      call(service, QLatin1String(service.path), service.interface,
           service.api == Api::SessionManager ? "Uninhibit" : "UnInhibit");
  message << token;
  return message;
}

}  // namespace

LinuxWakeLock::LinuxWakeLock(Connect connect) : connect_(std::move(connect)) {}

LinuxWakeLock::~LinuxWakeLock() {
  if (connecting_) QThreadPool::globalInstance()->waitForDone();  // the job uses `this`
  if (held_) bus_->send(held_->release);
}

void LinuxWakeLock::hold(Awake what) {
  if (what == wanted_) return;
  wanted_ = what;
  update();
}

void LinuxWakeLock::update() {
  // One step at a time. Playback may be paused before the cookie needed to let go is here:
  // the reply comes back to this function, which then sees what is wanted by now.
  if (connecting_ || requesting_) return;
  if (held_ && held_->what != wanted_) {
    bus_->send(held_->release);
    held_.reset();
  }
  if (held_ || wanted_ == Awake::No) return;
  if (bus_) {
    request(wanted_, 0);
  } else {
    connectToBus();
  }
}

// Connecting waits for the bus to answer, so it happens off the UI thread. Calls don't wait.
void LinuxWakeLock::connectToBus() {
  connecting_ = true;
  QThreadPool::globalInstance()->start([this] {
    const QDBusConnection bus = connect_();
    QMetaObject::invokeMethod(
        this,
        [this, bus] {
          connecting_ = false;
          if (!bus.isConnected()) return;  // no session bus; the next video tries again
          bus_ = bus;
          update();
        },
        Qt::QueuedConnection);
  });
}

void LinuxWakeLock::request(Awake what, std::size_t index) {
  // The screen saver service can't leave the display alone.
  if (what == Awake::System && kServices[index].api == Api::ScreenSaver) ++index;
  const Service& service = kServices[index];
  requesting_ = true;
  const QString reason = what == Awake::Display ? tr("Playing a video") : tr("Playing audio");
  auto* watcher =
      new QDBusPendingCallWatcher(bus_->asyncCall(inhibitCall(service, what, reason)));
  // The watcher outlives this object if it has to, to release what is granted too late.
  connect(watcher, &QDBusPendingCallWatcher::finished, watcher,
          [self = QPointer<LinuxWakeLock>(this), bus = *bus_, what, index,
           &service](QDBusPendingCallWatcher* w) {
            w->deleteLater();
            const QDBusMessage reply = w->reply();
            const bool granted =
                reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty();
            if (!self) {
              if (granted) bus.send(releaseCall(service, reply.arguments().constFirst()));
              return;
            }
            self->requesting_ = false;
            if (granted) {
              self->held_ = Held{what, releaseCall(service, reply.arguments().constFirst())};
              self->update();
            } else if (self->wanted_ != what) {
              self->update();
            } else if (index + 1 < std::size(kServices)) {
              self->request(what, index + 1);
            }  // else nobody here can do it
          });
}

std::unique_ptr<WakeLock> WakeLock::create() { return std::make_unique<LinuxWakeLock>(); }

}  // namespace chobi
