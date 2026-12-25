// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/MediaControlsLinux.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QCoreApplication>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QThreadPool>

#include "app/MediaPath.h"

namespace chobi {
namespace {

using core::Action;
using Status = core::NowPlaying::Status;

constexpr char kName[] = "org.mpris.MediaPlayer2.chobi";
constexpr char kPath[] = "/org/mpris/MediaPlayer2";
constexpr char kPlayerInterface[] = "org.mpris.MediaPlayer2.Player";
constexpr char kBus[] = "org.freedesktop.DBus";

// The bus's own numbers.
constexpr uint kDoNotQueue = 4;
constexpr uint kPrimaryOwner = 1;
constexpr uint kAlreadyOwner = 4;

// As in the speed menu.
constexpr double kMinimumRate = 0.5;
constexpr double kMaximumRate = 2.0;

qlonglong toMicroseconds(double seconds) {
  // Broken files report absurd times; converting those would be undefined.
  constexpr double kMax = 1e12;  // seconds
  return std::isfinite(seconds) ? std::llround(std::clamp(seconds, 0.0, kMax) * 1e6) : 0;
}

QDBusMessage busCall(const char* method) {
  return QDBusMessage::createMethodCall(QLatin1String(kBus),
                                        QStringLiteral("/org/freedesktop/DBus"),
                                        QLatin1String(kBus), QLatin1String(method));
}

}  // namespace

LinuxMediaControls::LinuxMediaControls(Connect connect) : connect_(std::move(connect)) {
  new MprisRoot(this);
  new MprisPlayer(this);
}

LinuxMediaControls::~LinuxMediaControls() {
  if (connecting_) QThreadPool::globalInstance()->waitForDone();  // the job uses `this`
  if (!bus_) return;
  bus_->unregisterObject(QLatin1String(kPath));
  if (!name_.isEmpty()) bus_->send(busCall("ReleaseName") << name_);  // even if still on its way
}

QDBusObjectPath LinuxMediaControls::trackId() const {
  return QDBusObjectPath(
      QStringLiteral("/io/github/dev_taosif_net/Chobi/video/%1").arg(now_.id));
}

void LinuxMediaControls::show(const core::NowPlaying& now) {
  now_ = now;
  if (bus_) {
    publish();
  } else if (now.status != Status::Stopped) {
    connectToBus();
  }
}

void LinuxMediaControls::setPosition(double seconds, bool jumped) {
  position_ = seconds;
  if (jumped && hasName_) emit findChild<MprisPlayer*>()->Seeked(toMicroseconds(seconds));
}

// Connecting waits for the bus to answer, so it happens off the UI thread. Calls don't wait.
void LinuxMediaControls::connectToBus() {
  if (connecting_) return;
  connecting_ = true;
  QThreadPool::globalInstance()->start([this] {
    const QDBusConnection bus = connect_();
    QMetaObject::invokeMethod(
        this,
        [this, bus] {
          connecting_ = false;
          if (!bus.isConnected()) return;  // no session bus; the next video tries again
          bus_ = bus;
          // Before the name: whoever sees it asks at once.
          if (bus_->registerObject(QLatin1String(kPath), this, QDBusConnection::ExportAdaptors)) {
            requestName(QLatin1String(kName));
          }
        },
        Qt::QueuedConnection);
  });
}

// QDBusConnection::registerService() would wait for the answer.
void LinuxMediaControls::requestName(const QString& name) {
  name_ = name;
  auto* watcher = new QDBusPendingCallWatcher(
      bus_->asyncCall(busCall("RequestName") << name << kDoNotQueue), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, name](QDBusPendingCallWatcher* w) {
            w->deleteLater();
            const QDBusMessage reply = w->reply();
            if (reply.type() != QDBusMessage::ReplyMessage) return;
            const uint result = reply.arguments().value(0).toUInt();
            if (result == kPrimaryOwner || result == kAlreadyOwner) {
              hasName_ = true;
              publish();
            } else if (name == QLatin1String(kName)) {  // another Chobi window has it
              requestName(QStringLiteral("%1.instance%2")
                              .arg(name)
                              .arg(QCoreApplication::applicationPid()));
            }
          });
}

// Tells clients which of the player's properties changed.
void LinuxMediaControls::publish() {
  if (!hasName_) return;
  const MprisPlayer* player = findChild<MprisPlayer*>();
  const QVariantMap current{
      {QStringLiteral("PlaybackStatus"), player->playbackStatus()},
      {QStringLiteral("Rate"), player->rate()},
      {QStringLiteral("Metadata"), player->metadata()},
      {QStringLiteral("Volume"), player->volume()},
      {QStringLiteral("CanGoNext"), player->hasNeighbours()},
      {QStringLiteral("CanGoPrevious"), player->hasNeighbours()},
      {QStringLiteral("CanPlay"), player->isOpen()},
      {QStringLiteral("CanPause"), player->isOpen()},
      {QStringLiteral("CanSeek"), player->canSeek()},
  };
  QVariantMap changed;
  for (auto it = current.cbegin(); it != current.cend(); ++it) {
    if (sent_.value(it.key()) != it.value()) changed.insert(it.key(), it.value());
  }
  if (changed.isEmpty()) return;
  sent_ = current;
  QDBusMessage message = QDBusMessage::createSignal(
      QLatin1String(kPath), QStringLiteral("org.freedesktop.DBus.Properties"),
      QStringLiteral("PropertiesChanged"));
  message << QLatin1String(kPlayerInterface) << changed << QStringList();
  bus_->send(message);
}

std::unique_ptr<MediaControls> MediaControls::create() {
  return std::make_unique<LinuxMediaControls>();
}

MprisRoot::MprisRoot(LinuxMediaControls* controls)
    : QDBusAbstractAdaptor(controls), controls_(controls) {}

QStringList MprisRoot::uriSchemes() const {
  return QStringList{QStringLiteral("file")} + networkSchemes();
}

QStringList MprisRoot::mimeTypes() const {
  // From the .desktop file, by CMake.
  return QStringLiteral(CHOBI_MIME_TYPES).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

void MprisRoot::Raise() { emit controls_->raiseRequested(); }

void MprisRoot::Quit() { emit controls_->triggered(Action::Quit); }

MprisPlayer::MprisPlayer(LinuxMediaControls* controls)
    : QDBusAbstractAdaptor(controls), controls_(controls) {}

QString MprisPlayer::playbackStatus() const {
  switch (controls_->now().status) {
    case Status::Playing: return QStringLiteral("Playing");
    case Status::Paused: return QStringLiteral("Paused");
    case Status::Stopped: break;
  }
  return QStringLiteral("Stopped");
}

double MprisPlayer::rate() const { return controls_->now().speed; }
double MprisPlayer::minimumRate() const { return kMinimumRate; }
double MprisPlayer::maximumRate() const { return kMaximumRate; }

void MprisPlayer::setRate(double rate) {
  if (!std::isfinite(rate)) return;
  if (rate == 0) {  // the specification: act as if Pause was called
    Pause();
  } else {
    emit controls_->speedRequested(std::clamp(rate, kMinimumRate, kMaximumRate));
  }
}

// No xesam:url: any program on the bus can read this, and where the user keeps a video, or the
// access token in a stream's address, is nobody's business.
QVariantMap MprisPlayer::metadata() const {
  const core::NowPlaying& now = controls_->now();
  if (now.status == Status::Stopped) return {};
  QVariantMap data{{QStringLiteral("mpris:trackid"), QVariant::fromValue(controls_->trackId())},
                   {QStringLiteral("xesam:title"), QString::fromStdString(now.title)}};
  if (now.duration > 0) data.insert(QStringLiteral("mpris:length"), toMicroseconds(now.duration));
  return data;
}

double MprisPlayer::volume() const { return controls_->now().volume / 100; }

void MprisPlayer::setVolume(double volume) {
  if (std::isfinite(volume)) emit controls_->volumeRequested(std::clamp(volume, 0.0, 1.0) * 100);
}

qlonglong MprisPlayer::position() const {
  return isOpen() ? toMicroseconds(controls_->position()) : 0;
}

bool MprisPlayer::hasNeighbours() const { return controls_->now().hasNeighbours; }
bool MprisPlayer::isOpen() const { return controls_->now().status != Status::Stopped; }
bool MprisPlayer::canSeek() const { return isOpen() && controls_->now().duration > 0; }

void MprisPlayer::Next() { emit controls_->triggered(Action::NextFile); }
void MprisPlayer::Previous() { emit controls_->triggered(Action::PreviousFile); }
void MprisPlayer::Pause() { emit controls_->triggered(Action::Pause); }
void MprisPlayer::PlayPause() { emit controls_->triggered(Action::TogglePause); }
void MprisPlayer::Stop() { emit controls_->triggered(Action::Stop); }
void MprisPlayer::Play() { emit controls_->triggered(Action::Play); }

void MprisPlayer::Seek(qlonglong Offset) {
  if (canSeek()) emit controls_->seekByRequested(static_cast<double>(Offset) / 1e6);
}

void MprisPlayer::SetPosition(const QDBusObjectPath& TrackId, qlonglong Position) {
  // Meant for a video that was replaced in the meantime, or beyond the end.
  if (!canSeek() || TrackId != controls_->trackId()) return;
  if (Position < 0 || Position > toMicroseconds(controls_->now().duration)) return;
  emit controls_->seekToRequested(static_cast<double>(Position) / 1e6);
}

void MprisPlayer::OpenUri(const QString& Uri) {
  if (const auto source = mediaSourceFromUrl(QUrl(Uri))) {
    emit controls_->openRequested(source->location);
  }
}

}  // namespace chobi
