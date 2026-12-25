// SPDX-License-Identifier: GPL-3.0-or-later
// The real wake lock. Linux: against fake desktop services on a private session bus (CMake runs
// this test under dbus-run-session). Windows: the calling thread's real execution state.
#include <QtTest>

#include "app/WakeLock.h"

using chobi::core::Awake;

#ifdef Q_OS_WIN

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

class WakeLockTest : public QObject {
  Q_OBJECT

  // Setting a state returns the one before it.
  static EXECUTION_STATE takeState() { return SetThreadExecutionState(ES_CONTINUOUS); }

 private slots:
  void setsTheThreadsState() {
    auto lock = chobi::WakeLock::create();
    lock->hold(Awake::Display);
    QCOMPARE(takeState(), EXECUTION_STATE(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED));
    lock->hold(Awake::System);
    QCOMPARE(takeState(), EXECUTION_STATE(ES_CONTINUOUS | ES_SYSTEM_REQUIRED));
    lock->hold(Awake::Display);
    lock->hold(Awake::No);
    QCOMPARE(takeState(), EXECUTION_STATE(ES_CONTINUOUS));
    lock->hold(Awake::Display);
    lock.reset();
    QCOMPARE(takeState(), EXECUTION_STATE(ES_CONTINUOUS));
  }
};

#else

#include <atomic>

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusObjectPath>
#include <QDBusPendingCall>

#include "app/WakeLockLinux.h"

using chobi::LinuxWakeLock;

namespace {

constexpr char kFakeBus[] = "fake-desktop";

QDBusConnection fakeBus() { return QDBusConnection(QLatin1String(kFakeBus)); }

}  // namespace

// Grants requests with increasing cookies and notes what it was asked.
class FakeService : public QObject, protected QDBusContext {
  Q_OBJECT

 public:
  FakeService(const char* name, const char* path) : name_(QLatin1String(name)) {
    ok = fakeBus().registerObject(QLatin1String(path), this, QDBusConnection::ExportAllSlots) &&
         fakeBus().registerService(name_);
  }
  ~FakeService() override { fakeBus().unregisterService(name_); }

  bool ok = false;
  bool holdReplies = false;
  QStringList log;
  QList<QDBusMessage> waiting;

  void answerAll() {
    holdReplies = false;
    for (const QDBusMessage& m : std::as_const(waiting)) {
      fakeBus().send(m.createReply(QVariant::fromValue(++cookie_)));
    }
    waiting.clear();
  }

 protected:
  uint grant(const QString& what) {
    log << what;
    if (holdReplies) {
      setDelayedReply(true);
      waiting << message();
      return 0;
    }
    return ++cookie_;
  }

 private:
  QString name_;
  uint cookie_ = 40;
};

class FakeScreenSaver final : public FakeService {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")
 public:
  FakeScreenSaver() : FakeService("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver") {}
 public slots:
  uint Inhibit(const QString& app, const QString&) { return grant("inhibit " + app); }
  void UnInhibit(uint cookie) { log << QStringLiteral("release %1").arg(cookie); }
};

class FakeSessionManager final : public FakeService {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.gnome.SessionManager")
 public:
  FakeSessionManager() : FakeService("org.gnome.SessionManager", "/org/gnome/SessionManager") {}
 public slots:
  uint Inhibit(const QString& app, uint, const QString&, uint flags) {
    return grant(QStringLiteral("inhibit %1 %2").arg(app).arg(flags));
  }
  void Uninhibit(uint cookie) { log << QStringLiteral("release %1").arg(cookie); }
};

class FakePowerManagement final : public FakeService {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PowerManagement.Inhibit")
 public:
  FakePowerManagement()
      : FakeService("org.freedesktop.PowerManagement", "/org/freedesktop/PowerManagement/Inhibit") {
  }
 public slots:
  uint Inhibit(const QString& app, const QString&) { return grant("inhibit " + app); }
  void UnInhibit(uint cookie) { log << QStringLiteral("release %1").arg(cookie); }
};

class FakePortalRequest final : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Request")
 public:
  int closed = 0;
 public slots:
  void Close() { ++closed; }
};

class FakePortal final : public FakeService {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Inhibit")
 public:
  FakePortal() : FakeService("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop") {
    fakeBus().registerObject("/request/1", &request, QDBusConnection::ExportAllSlots);
  }
  FakePortalRequest request;
 public slots:
  QDBusObjectPath Inhibit(const QString&, uint flags, const QVariantMap& options) {
    log << QStringLiteral("inhibit %1 %2").arg(flags).arg(options.contains("reason"));
    return QDBusObjectPath("/request/1");
  }
};

class WakeLockTest : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase() {
    // Never on the developer's own desktop: the fakes would take the place of its services.
    if (qEnvironmentVariableIsEmpty("CHOBI_PRIVATE_BUS")) {
      QSKIP("needs a private session bus (dbus-run-session)");
    }
    QVERIFY(QDBusConnection::connectToBus(QDBusConnection::SessionBus, QLatin1String(kFakeBus))
                .isConnected());
  }

  // A lock that goes with its test releases without waiting. Messages keep their order, so once this
  // one is answered, the release can't end up in the next test's fake any more.
  void cleanup() {
    const QDBusPendingCall ping = QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(fakeBus().baseService(), QStringLiteral("/"),
                                       QStringLiteral("org.freedesktop.DBus.Peer"),
                                       QStringLiteral("Ping")));
    QTRY_VERIFY(ping.isFinished());
    QCoreApplication::processEvents();
  }

  void displayUsesTheScreenSaverService() {
    FakeScreenSaver saver;
    FakeSessionManager session;
    QVERIFY(saver.ok && session.ok);
    LinuxWakeLock lock;
    lock.hold(Awake::Display);
    QTRY_COMPARE(saver.log, QStringList({"inhibit Chobi"}));
    lock.hold(Awake::No);
    QTRY_COMPARE(saver.log, QStringList({"inhibit Chobi", "release 41"}));
    lock.hold(Awake::Display);
    QTRY_COMPARE(saver.log.size(), 3);
    QVERIFY(session.log.isEmpty());
  }

  void soundOnlyBlocksSleep() {
    FakeScreenSaver saver;
    FakeSessionManager session;
    FakePowerManagement power;
    LinuxWakeLock lock;
    lock.hold(Awake::System);
    QTRY_COMPARE(session.log, QStringList({"inhibit Chobi 4"}));
    lock.hold(Awake::Display);  // the next file is a video
    QTRY_COMPARE(saver.log, QStringList({"inhibit Chobi"}));
    QTRY_COMPARE(session.log, QStringList({"inhibit Chobi 4", "release 41"}));
    QVERIFY(power.log.isEmpty());
  }

  void soundOnPlasma() {
    FakeScreenSaver saver;
    FakePowerManagement power;
    LinuxWakeLock lock;
    lock.hold(Awake::System);
    QTRY_COMPARE(power.log, QStringList({"inhibit Chobi"}));
    lock.hold(Awake::No);
    QTRY_COMPARE(power.log, QStringList({"inhibit Chobi", "release 41"}));
    QVERIFY(saver.log.isEmpty());
  }

  void fallsBackToThePortal() {
    FakePortal portal;
    LinuxWakeLock lock;
    lock.hold(Awake::Display);
    QTRY_COMPARE(portal.log, QStringList({"inhibit 8 1"}));
    lock.hold(Awake::No);
    QTRY_COMPARE(portal.request.closed, 1);
    lock.hold(Awake::System);
    QTRY_COMPARE(portal.log, QStringList({"inhibit 8 1", "inhibit 4 1"}));
  }

  void pausedBeforeTheReply() {
    FakeScreenSaver saver;
    saver.holdReplies = true;
    LinuxWakeLock lock;
    lock.hold(Awake::Display);
    QTRY_COMPARE(saver.waiting.size(), 1);
    lock.hold(Awake::No);
    QTest::qWait(50);
    QCOMPARE(saver.log, QStringList({"inhibit Chobi"}));  // there is no cookie to release yet
    saver.answerAll();
    QTRY_COMPARE(saver.log, QStringList({"inhibit Chobi", "release 41"}));
  }

  void pausedAndResumedBeforeTheReply() {
    FakeScreenSaver saver;
    saver.holdReplies = true;
    LinuxWakeLock lock;
    lock.hold(Awake::Display);
    QTRY_COMPARE(saver.waiting.size(), 1);
    lock.hold(Awake::No);
    lock.hold(Awake::Display);
    saver.answerAll();
    QTest::qWait(100);
    QCOMPARE(saver.log, QStringList({"inhibit Chobi"}));  // the one request serves both
    lock.hold(Awake::No);
    QTRY_COMPARE(saver.log, QStringList({"inhibit Chobi", "release 41"}));
  }

  void destructionReleases() {
    FakeScreenSaver saver;
    {
      LinuxWakeLock lock;
      lock.hold(Awake::Display);
      QTRY_COMPARE(saver.log.size(), 1);
      QTest::qWait(50);  // the reply
    }
    QTRY_COMPARE(saver.log, QStringList({"inhibit Chobi", "release 41"}));

    saver.log.clear();
    saver.holdReplies = true;
    {
      LinuxWakeLock lock;
      lock.hold(Awake::Display);
      QTRY_COMPARE(saver.waiting.size(), 1);
    }
    saver.answerAll();
    QTRY_COMPARE(saver.log, QStringList({"inhibit Chobi", "release 42"}));
  }

  void connectsOnlyForPlayback() {
    std::atomic<int> connections{0};
    LinuxWakeLock lock([&connections] {
      ++connections;
      return QDBusConnection::sessionBus();
    });
    lock.hold(Awake::No);
    QTest::qWait(50);
    QCOMPARE(connections.load(), 0);
  }

  void silentWithoutBusOrService() {
    QTest::failOnWarning(QRegularExpression(".*"));
    LinuxWakeLock noBus([] {
      return QDBusConnection::connectToBus(QStringLiteral("unix:path=/nonexistent/bus"),
                                           QStringLiteral("no-bus"));
    });
    LinuxWakeLock noService;  // the bus is there, but no desktop
    for (LinuxWakeLock* lock : {&noBus, &noService}) {
      lock->hold(Awake::Display);
      QTest::qWait(100);
      lock->hold(Awake::System);
      lock->hold(Awake::No);
      lock->hold(Awake::Display);
    }
    QTest::qWait(100);

    FakeScreenSaver saver;  // a desktop that starts late is found by the next video
    // On a busy machine the lock may still be asking around for the last video.
    const auto nextVideo = [&noService] {
      noService.hold(Awake::No);
      noService.hold(Awake::Display);
      return false;
    };
    QTRY_VERIFY(!saver.log.isEmpty() || nextVideo());
    QCOMPARE(saver.log.first(), QStringLiteral("inhibit Chobi"));
  }

  void destroyedWhileConnecting() {
    LinuxWakeLock lock([] {
      QThread::msleep(50);
      return QDBusConnection::sessionBus();
    });
    lock.hold(Awake::Display);
  }
};

#endif

QTEST_GUILESS_MAIN(WakeLockTest)
#include "test_wake_lock.moc"
