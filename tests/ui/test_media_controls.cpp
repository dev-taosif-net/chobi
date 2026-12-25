// SPDX-License-Identifier: GPL-3.0-or-later
// The real media controls. Linux: seen through a client's own connection to a private session bus
// (CMake runs this test under dbus-run-session). Windows: only that they come and go safely; a
// build server may have no media features at all.
#include <QtTest>

#include "app/MediaControls.h"

using chobi::MediaControls;
using chobi::core::Action;
using chobi::core::NowPlaying;
using Status = chobi::core::NowPlaying::Status;

namespace {

NowPlaying film(Status status = Status::Playing) {
  NowPlaying now;
  now.status = status;
  now.id = 3;
  now.title = "<i>Film</i> & \xE0\xA6\x86\xE0\xA6\xAE\xE0\xA6\xBF";
  now.duration = 600;
  now.volume = 80;
  now.hasNeighbours = true;
  return now;
}

}  // namespace

#ifdef Q_OS_WIN

class MediaControlsTest : public QObject {
  Q_OBJECT

 private slots:
  void comeAndGo() {
    for (int i = 0; i < 5; ++i) {
      auto controls = MediaControls::create();
      QVERIFY(!controls->takesKeys());  // nothing is open
      controls->show(film());
      controls->setPosition(30, true);
      if (i % 2 != 0) QTest::qWait(100);  // gone in the middle of starting, and later
      controls->show(film(Status::Paused));
      controls->show({});
    }
  }

  void keysOnlyWhileSomethingIsOpen() {
    auto controls = MediaControls::create();
    controls->show(film());
    if (!QTest::qWaitFor([&] { return controls->takesKeys(); }, 5000)) {
      QSKIP("no media controls on this system");
    }
    controls->show({});
    QTRY_VERIFY(!controls->takesKeys());
    controls->show(film());
    QTRY_VERIFY(controls->takesKeys());
  }
};

#else

#include <atomic>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingReply>
#include <QDBusVariant>

#include "app/MediaControlsLinux.h"

using chobi::LinuxMediaControls;

namespace {

const QString kName = QStringLiteral("org.mpris.MediaPlayer2.chobi");
const QString kPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kRoot = QStringLiteral("org.mpris.MediaPlayer2");
const QString kPlayer = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");

// The desktop's side: a connection of its own, so everything goes through the bus.
QDBusConnection client() { return QDBusConnection(QStringLiteral("client")); }

// Not a blocking call: the player answers on this thread.
QDBusMessage ask(const QString& interface, const QString& method,
                 const QVariantList& arguments = {}, const QString& service = kName) {
  QDBusMessage message = QDBusMessage::createMethodCall(service, kPath, interface, method);
  message.setArguments(arguments);
  QDBusPendingCall call = client().asyncCall(message);
  if (!QTest::qWaitFor([&] { return call.isFinished(); }, 5000)) return {};
  return call.reply();
}

QVariant get(const QString& interface, const QString& property) {
  return ask(kProperties, "Get", {interface, property})
      .arguments()
      .value(0)
      .value<QDBusVariant>()
      .variant();
}

QVariant player(const char* property) { return get(kPlayer, QLatin1String(property)); }

QVariantMap metadata() { return qdbus_cast<QVariantMap>(player("Metadata")); }

QDBusMessage set(const char* property, const QVariant& value) {
  return ask(kProperties, "Set",
             {kPlayer, QLatin1String(property), QVariant::fromValue(QDBusVariant(value))});
}

bool owned(const QString& name) { return client().interface()->isServiceRegistered(name); }

}  // namespace

class SignalLog : public QObject {
  Q_OBJECT

 public:
  SignalLog() {
    client().connect({}, kPath, kProperties, "PropertiesChanged", this,
                     SLOT(onChanged(QString, QVariantMap, QStringList)));
    client().connect({}, kPath, kPlayer, "Seeked", this, SLOT(onSeeked(qlonglong)));
  }
  ~SignalLog() override {
    client().disconnect({}, kPath, kProperties, "PropertiesChanged", this,
                        SLOT(onChanged(QString, QVariantMap, QStringList)));
    client().disconnect({}, kPath, kPlayer, "Seeked", this, SLOT(onSeeked(qlonglong)));
  }

  QList<QVariantMap> changes;
  QList<qlonglong> seeks;

 public slots:
  void onChanged(const QString& interface, const QVariantMap& changed, const QStringList& gone) {
    QCOMPARE(interface, kPlayer);
    QVERIFY(gone.isEmpty());
    changes << changed;
  }
  void onSeeked(qlonglong position) { seeks << position; }
};

class MediaControlsTest : public QObject {
  Q_OBJECT

  // Shown on the bus and known there.
  void start(LinuxMediaControls& controls, const NowPlaying& now = film()) {
    SignalLog log;
    controls.show(now);
    QTRY_VERIFY(owned(kName));
    QTRY_VERIFY(!log.changes.isEmpty());  // it has heard so too
  }

 private slots:
  void initTestCase() {
    // Never on the developer's own desktop: it would show the test's videos.
    if (qEnvironmentVariableIsEmpty("CHOBI_PRIVATE_BUS")) {
      QSKIP("needs a private session bus (dbus-run-session)");
    }
    QVERIFY(QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("client"))
                .isConnected());
    qRegisterMetaType<Action>();
  }

  void cleanup() { QTRY_VERIFY(!owned(kName)); }

  void theProgram() {
    LinuxMediaControls controls;
    start(controls);
    const QVariantMap all =
        qdbus_cast<QVariantMap>(ask(kProperties, "GetAll", {kRoot}).arguments().value(0));
    QCOMPARE(all.value("CanQuit"), QVariant(true));
    QCOMPARE(all.value("CanRaise"), QVariant(true));
    QCOMPARE(all.value("HasTrackList"), QVariant(false));
    QCOMPARE(all.value("Identity"), QVariant("Chobi"));
    QCOMPARE(all.value("DesktopEntry"), QVariant("io.github.dev_taosif_net.Chobi"));
    const QStringList schemes = all.value("SupportedUriSchemes").toStringList();
    QVERIFY(schemes.contains("file") && schemes.contains("https"));
    const QStringList types = all.value("SupportedMimeTypes").toStringList();
    QVERIFY(types.contains("video/x-matroska") && types.contains("video/mp4"));
    for (const QString& type : types) {
      QVERIFY2(QRegularExpression("^[a-z]+/[a-z0-9.+-]+$").match(type).hasMatch(),
               qPrintable(type));
    }

    QSignalSpy triggered(&controls, &MediaControls::triggered);
    QSignalSpy raised(&controls, &MediaControls::raiseRequested);
    QCOMPARE(ask(kRoot, "Raise").type(), QDBusMessage::ReplyMessage);
    QCOMPARE(raised.size(), 1);
    QCOMPARE(ask(kRoot, "Quit").type(), QDBusMessage::ReplyMessage);
    QCOMPARE(triggered.size(), 1);
    QCOMPARE(triggered[0][0].value<Action>(), Action::Quit);
  }

  void theVideo() {
    LinuxMediaControls controls;
    start(controls);
    controls.setPosition(12.5, false);
    const QVariantMap all =
        qdbus_cast<QVariantMap>(ask(kProperties, "GetAll", {kPlayer}).arguments().value(0));
    QCOMPARE(all.value("PlaybackStatus"), QVariant("Playing"));
    QCOMPARE(all.value("Rate"), QVariant(1.0));
    QVERIFY(all.value("MinimumRate").toDouble() <= 1 && all.value("MaximumRate").toDouble() >= 1);
    QCOMPARE(all.value("Volume"), QVariant(0.8));
    QCOMPARE(all.value("Position"), QVariant(12500000LL));
    for (const char* can : {"CanGoNext", "CanGoPrevious", "CanPlay", "CanPause", "CanSeek",
                            "CanControl"}) {
      QCOMPARE(all.value(can), QVariant(true));
    }
    const QVariantMap data = qdbus_cast<QVariantMap>(all.value("Metadata"));
    QCOMPARE(data.value("xesam:title").toString(), QString::fromStdString(film().title));
    QCOMPARE(data.value("mpris:length"), QVariant(600000000LL));
    QVERIFY(data.value("mpris:trackid").canConvert<QDBusObjectPath>());
    QVERIFY(!data.contains("xesam:url"));

    controls.setPosition(13, false);
    QCOMPARE(player("Position"), QVariant(13000000LL));
    controls.setPosition(-1, false);
    QCOMPARE(player("Position"), QVariant(0LL));
    controls.setPosition(qInf(), false);
    QCOMPARE(player("Position"), QVariant(0LL));
  }

  void changesAreAnnounced() {
    LinuxMediaControls controls;
    SignalLog log;
    start(controls);
    QTRY_COMPARE(log.changes.size(), 1);  // everything, for those who watched for the name
    QVERIFY(log.changes[0].contains("Metadata"));
    log.changes.clear();

    NowPlaying now = film(Status::Paused);
    controls.show(now);
    QTRY_COMPARE(log.changes.size(), 1);
    QCOMPARE(log.changes[0], QVariantMap({{"PlaybackStatus", "Paused"}}));

    now.volume = 50;
    now.speed = 1.5;
    controls.show(now);
    QTRY_COMPARE(log.changes.size(), 2);
    QCOMPARE(log.changes[1], QVariantMap({{"Volume", 0.5}, {"Rate", 1.5}}));

    controls.show(now);  // nothing new
    for (int i = 0; i < 50; ++i) controls.setPosition(i, false);
    now.title = "Next";
    now.id = 4;
    now.duration = 0;  // a live stream
    controls.show(now);
    QTRY_COMPARE(log.changes.size(), 3);
    QCOMPARE(log.changes[2].keys(), QStringList({"CanSeek", "Metadata"}));
    QVERIFY(!metadata().contains("mpris:length"));

    controls.show({});
    QTRY_COMPARE(log.changes.size(), 4);
    QCOMPARE(log.changes[3].value("PlaybackStatus"), QVariant("Stopped"));
    QCOMPARE(log.changes[3].value("CanPlay"), QVariant(false));
    QVERIFY(metadata().isEmpty());
    QVERIFY(log.seeks.isEmpty());
  }

  void seekedOnlyAfterAJump() {
    LinuxMediaControls controls;
    SignalLog log;
    start(controls);
    controls.setPosition(1, false);
    controls.setPosition(42.5, true);
    controls.setPosition(42.6, false);
    QTRY_COMPARE(log.seeks, QList<qlonglong>{42500000});
    QCOMPARE(player("Position"), QVariant(42600000LL));
    QCOMPARE(log.seeks.size(), 1);
  }

  void buttons_data() {
    QTest::addColumn<QString>("method");
    QTest::addColumn<Action>("action");
    QTest::newRow("Play") << "Play" << Action::Play;
    QTest::newRow("Pause") << "Pause" << Action::Pause;
    QTest::newRow("PlayPause") << "PlayPause" << Action::TogglePause;
    QTest::newRow("Stop") << "Stop" << Action::Stop;
    QTest::newRow("Next") << "Next" << Action::NextFile;
    QTest::newRow("Previous") << "Previous" << Action::PreviousFile;
  }

  void buttons() {
    QFETCH(QString, method);
    QFETCH(Action, action);
    LinuxMediaControls controls;
    start(controls);
    QVERIFY(!controls.takesKeys());  // the desktop grabs them: what the window gets is its own
    QSignalSpy triggered(&controls, &MediaControls::triggered);
    QCOMPARE(ask(kPlayer, method).type(), QDBusMessage::ReplyMessage);
    QCOMPARE(triggered.size(), 1);
    QCOMPARE(triggered[0][0].value<Action>(), action);
  }

  void seeking() {
    LinuxMediaControls controls;
    start(controls);
    QSignalSpy by(&controls, &MediaControls::seekByRequested);
    QSignalSpy to(&controls, &MediaControls::seekToRequested);
    ask(kPlayer, "Seek", {-5000000LL});
    QCOMPARE(by.size(), 1);
    QCOMPARE(by[0][0].toDouble(), -5.0);

    const auto id = metadata().value("mpris:trackid");
    const auto setPosition = [](const QVariant& track, qlonglong position) {
      QCOMPARE(ask(kPlayer, "SetPosition", {track, position}).type(), QDBusMessage::ReplyMessage);
    };
    setPosition(id, 90000000);
    QCOMPARE(to.size(), 1);
    QCOMPARE(to[0][0].toDouble(), 90.0);
    setPosition(id, -1);
    setPosition(id, 600000001);
    setPosition(QVariant::fromValue(QDBusObjectPath("/another/video")), 90000000);
    QCOMPARE(to.size(), 1);

    NowPlaying live = film();
    live.duration = 0;
    controls.show(live);
    ask(kPlayer, "Seek", {5000000LL});
    setPosition(id, 0);
    QCOMPARE(by.size(), 1);
    QCOMPARE(to.size(), 1);
  }

  void volumeAndRate() {
    LinuxMediaControls controls;
    start(controls);
    QSignalSpy volume(&controls, &MediaControls::volumeRequested);
    QSignalSpy speed(&controls, &MediaControls::speedRequested);
    QSignalSpy triggered(&controls, &MediaControls::triggered);
    for (double v : {0.25, 7.0, -3.0, qQNaN()}) set("Volume", v);
    QCOMPARE(volume.size(), 3);
    QCOMPARE(volume[0][0].toDouble(), 25.0);
    QCOMPARE(volume[1][0].toDouble(), 100.0);
    QCOMPARE(volume[2][0].toDouble(), 0.0);
    for (double v : {1.5, 50.0, -1.0, qInf()}) set("Rate", v);
    QCOMPARE(speed.size(), 3);
    QCOMPARE(speed[0][0].toDouble(), 1.5);
    QCOMPARE(speed[1][0].toDouble(), player("MaximumRate").toDouble());
    QCOMPARE(speed[2][0].toDouble(), player("MinimumRate").toDouble());
    QVERIFY(triggered.isEmpty());
    set("Rate", 0.0);
    QCOMPARE(triggered.size(), 1);
    QCOMPARE(triggered[0][0].value<Action>(), Action::Pause);
    QCOMPARE(set("PlaybackStatus", "Playing").type(), QDBusMessage::ErrorMessage);  // read-only
  }

  void openUri() {
    LinuxMediaControls controls;
    start(controls);
    QSignalSpy open(&controls, &MediaControls::openRequested);
    ask(kPlayer, "OpenUri", {"file:///videos/My%20film.mkv"});
    ask(kPlayer, "OpenUri", {"https://example.com/film.mkv"});
    QCOMPARE(open.size(), 2);
    QCOMPARE(open[0][0].toString(), QStringLiteral("/videos/My film.mkv"));
    QCOMPARE(open[1][0].toString(), QStringLiteral("https://example.com/film.mkv"));
    for (const char* no : {"", "film.mkv", "/etc/passwd", "javascript:1", "lavfi://testsrc",
                           "av://v4l2:/dev/video0"}) {
      ask(kPlayer, "OpenUri", {no});
    }
    QCOMPARE(open.size(), 2);
  }

  void aSecondWindowHasItsOwnName() {
    LinuxMediaControls first;
    start(first);
    const QString other =
        kName + QStringLiteral(".instance%1").arg(QCoreApplication::applicationPid());
    {
      // Another process, as far as the bus can tell.
      LinuxMediaControls second([] {
        return QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("second"));
      });
      NowPlaying now = film(Status::Paused);
      second.show(now);
      QTRY_VERIFY(owned(other));
      QSignalSpy toFirst(&first, &MediaControls::triggered);
      QSignalSpy toSecond(&second, &MediaControls::triggered);
      ask(kPlayer, "Play", {}, other);
      QCOMPARE(toFirst.size(), 0);
      QCOMPARE(toSecond.size(), 1);
      QCOMPARE(player("PlaybackStatus"), QVariant("Playing"));  // the first one's
    }
    QTRY_VERIFY(!owned(other));
    QVERIFY(owned(kName));
    QDBusConnection::disconnectFromBus(QStringLiteral("second"));
  }

  void connectsWithTheFirstVideoAndNeverBlocks() {
    std::atomic<int> connections{0};
    QSemaphore answer;
    LinuxMediaControls controls([&] {
      ++connections;
      answer.acquire();  // a bus that takes its time
      return QDBusConnection::sessionBus();
    });
    controls.show({});
    controls.setPosition(0, false);
    QTest::qWait(50);
    QCOMPARE(connections.load(), 0);
    controls.show(film(Status::Paused));  // would hang here
    controls.show(film());
    controls.setPosition(5, true);
    QTRY_COMPARE(connections.load(), 1);
    answer.release();
    QTRY_VERIFY(owned(kName));
    QCOMPARE(player("PlaybackStatus"), QVariant("Playing"));
    QCOMPARE(player("Position"), QVariant(5000000LL));
  }

  void silentWithoutABus() {
    QTest::failOnWarning(QRegularExpression(".*"));
    std::atomic<int> connections{0};
    LinuxMediaControls controls([&connections] {
      ++connections;
      return QDBusConnection::connectToBus(QStringLiteral("unix:path=/nonexistent/bus"),
                                           QStringLiteral("no-bus"));
    });
    for (int i = 1; i <= 3; ++i) {
      // Again and again: it only tries once it knows that the time before failed.
      QVERIFY(QTest::qWaitFor([&] {
        controls.show(film());
        controls.setPosition(i, true);
        controls.show({});
        return connections.load() >= i;
      }));
    }
  }

  void destroyedWhileStarting() {
    {
      LinuxMediaControls connecting([] {
        QThread::msleep(50);
        return QDBusConnection::sessionBus();
      });
      connecting.show(film());
    }
    for (int i = 0; i < 20; ++i) {  // some with the name on its way
      LinuxMediaControls controls;
      controls.show(film());
      QTest::qWait(i % 5);
    }
    QTRY_VERIFY(!owned(kName));
  }
};

#endif

QTEST_GUILESS_MAIN(MediaControlsTest)
#include "test_media_controls.moc"
