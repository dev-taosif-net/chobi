// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <optional>

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QStringList>
#include <QVariantMap>

#include "app/MediaControls.h"

namespace chobi {

// MPRIS (https://specifications.freedesktop.org/mpris-spec/latest/): the desktop finds players by
// their name on the session bus, reads what they play and calls their methods. It also grabs the
// media keys, so the focused window doesn't get them; on a desktop that doesn't, it does.
class LinuxMediaControls final : public MediaControls {
  Q_OBJECT

 public:
  using Connect = std::function<QDBusConnection()>;

  // `connect` runs on the thread pool, when the first video is opened.
  explicit LinuxMediaControls(Connect connect = &QDBusConnection::sessionBus);
  ~LinuxMediaControls() override;

  void show(const core::NowPlaying& now) override;
  void setPosition(double seconds, bool jumped) override;

  // For the two interfaces below.
  const core::NowPlaying& now() const { return now_; }
  double position() const { return position_; }
  QDBusObjectPath trackId() const;

 private:
  void connectToBus();
  void publish();
  void requestName(const QString& name);

  Connect connect_;
  std::optional<QDBusConnection> bus_;
  bool connecting_ = false;
  QString name_;          // asked for
  bool hasName_ = false;  // and granted: clients can see us
  core::NowPlaying now_;
  double position_ = 0;
  QVariantMap sent_;  // the player's properties as clients know them
};

class MprisRoot final : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
  Q_PROPERTY(bool CanQuit READ yes CONSTANT)
  Q_PROPERTY(bool CanRaise READ yes CONSTANT)
  Q_PROPERTY(bool HasTrackList READ no CONSTANT)
  Q_PROPERTY(QString Identity READ identity CONSTANT)
  Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
  Q_PROPERTY(QStringList SupportedUriSchemes READ uriSchemes CONSTANT)
  Q_PROPERTY(QStringList SupportedMimeTypes READ mimeTypes CONSTANT)

 public:
  explicit MprisRoot(LinuxMediaControls* controls);

  bool yes() const { return true; }
  bool no() const { return false; }
  QString identity() const { return QStringLiteral("Chobi"); }
  QString desktopEntry() const { return QStringLiteral("io.github.dev_taosif_net.Chobi"); }
  QStringList uriSchemes() const;
  QStringList mimeTypes() const;

 public slots:
  void Raise();
  void Quit();

 private:
  LinuxMediaControls* controls_;
};

class MprisPlayer final : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
  Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
  Q_PROPERTY(double Rate READ rate WRITE setRate)
  Q_PROPERTY(double MinimumRate READ minimumRate CONSTANT)
  Q_PROPERTY(double MaximumRate READ maximumRate CONSTANT)
  Q_PROPERTY(QVariantMap Metadata READ metadata)
  Q_PROPERTY(double Volume READ volume WRITE setVolume)
  Q_PROPERTY(qlonglong Position READ position)
  Q_PROPERTY(bool CanGoNext READ hasNeighbours)
  Q_PROPERTY(bool CanGoPrevious READ hasNeighbours)
  Q_PROPERTY(bool CanPlay READ isOpen)
  Q_PROPERTY(bool CanPause READ isOpen)
  Q_PROPERTY(bool CanSeek READ canSeek)
  Q_PROPERTY(bool CanControl READ canControl CONSTANT)

 public:
  explicit MprisPlayer(LinuxMediaControls* controls);

  QString playbackStatus() const;
  double rate() const;
  void setRate(double rate);
  double minimumRate() const;
  double maximumRate() const;
  QVariantMap metadata() const;
  double volume() const;
  void setVolume(double volume);
  qlonglong position() const;  // microseconds, like every time in MPRIS
  bool hasNeighbours() const;
  bool isOpen() const;
  bool canSeek() const;
  bool canControl() const { return true; }

 public slots:
  void Next();
  void Previous();
  void Pause();
  void PlayPause();
  void Stop();
  void Play();
  void Seek(qlonglong Offset);
  void SetPosition(const QDBusObjectPath& TrackId, qlonglong Position);
  void OpenUri(const QString& Uri);

 signals:
  void Seeked(qlonglong Position);

 private:
  LinuxMediaControls* controls_;
};

}  // namespace chobi
