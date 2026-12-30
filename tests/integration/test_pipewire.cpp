// SPDX-License-Identifier: GPL-3.0-or-later
// Linux only: whether Chobi keeps mpv away from a PipeWire that isn't there.
#include <mpv/client.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <clocale>
#include <memory>

#include <QDir>
#include <QFileInfo>
#include <QLocalServer>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

#include "engine/PipeWire.h"

class PipeWireTest : public QObject {
  Q_OBJECT

  std::unique_ptr<QTemporaryDir> dir;

  QString path(const char* name) const { return dir->filePath(name); }
  void look() { chobi::avoidMissingPipeWire(path("system").toUtf8()); }
  static bool keptOut() { return !qEnvironmentVariableIsEmpty("SPA_PLUGIN_DIR"); }

 private slots:
  void initTestCase() { std::setlocale(LC_NUMERIC, "C"); }

  void init() {
    dir = std::make_unique<QTemporaryDir>();
    QVERIFY(QDir(dir->path()).mkdir("user") && QDir(dir->path()).mkdir("system"));
    for (const char* name :
         {"SPA_PLUGIN_DIR", "PIPEWIRE_DEBUG", "PIPEWIRE_REMOTE", "PIPEWIRE_RUNTIME_DIR"}) {
      qunsetenv(name);
    }
    qputenv("XDG_RUNTIME_DIR", path("user").toUtf8());
  }

  void notThere() {
    look();
    QVERIFY(keptOut());
    qunsetenv("SPA_PLUGIN_DIR");
    qunsetenv("XDG_RUNTIME_DIR");
    look();
    QVERIFY(keptOut());
    qunsetenv("SPA_PLUGIN_DIR");
    qputenv("XDG_RUNTIME_DIR", QByteArray(300, 'x'));  // too long for a socket
    look();
    QVERIFY(keptOut());
  }

  void running_data() {
    QTest::addColumn<QString>("folder");
    QTest::newRow("for the user") << "user";
    QTest::newRow("for the whole system") << "system";
    QTest::newRow("in a folder of its own") << "own";
  }
  void running() {
    QFETCH(QString, folder);
    if (folder == "own") {
      QVERIFY(QDir(dir->path()).mkdir("own"));
      qputenv("PIPEWIRE_RUNTIME_DIR", path("own").toUtf8());
    }
    QLocalServer pipeWire;
    QVERIFY(pipeWire.listen(dir->filePath(folder) + "/pipewire-0"));
    look();
    QVERIFY(!keptOut());
  }

  // PipeWire crashed. Qt would remove the file.
  void onlyTheFileIsLeft() {
    const QByteArray file = path("user/pipewire-0").toUtf8();
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    qstrncpy(address.sun_path, file.constData(), sizeof address.sun_path);
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    QCOMPARE(bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address), 0);
    close(fd);
    QVERIFY(QFileInfo::exists(path("user/pipewire-0")));
    look();
    QVERIFY(keptOut());
  }

  void runningAgainAfterAnUpdate() {
    look();
    QVERIFY(keptOut());  // the updated Chobi inherits that
    QLocalServer pipeWire;
    QVERIFY(pipeWire.listen(path("user/pipewire-0")));
    look();
    QVERIFY(!keptOut());
    QVERIFY(!qEnvironmentVariableIsSet("PIPEWIRE_DEBUG"));
  }

  void whatTheUserSetStays() {
    qputenv("PIPEWIRE_DEBUG", "3");
    look();
    QCOMPARE(qgetenv("PIPEWIRE_DEBUG"), QByteArray("3"));
    qunsetenv("SPA_PLUGIN_DIR");
    qputenv("PIPEWIRE_REMOTE", "elsewhere");
    look();
    QVERIFY(!keptOut());
    qunsetenv("PIPEWIRE_REMOTE");
    QLocalServer pipeWire;
    QVERIFY(pipeWire.listen(path("user/pipewire-0")));
    qputenv("SPA_PLUGIN_DIR", "/opt/spa");
    look();
    QCOMPARE(qgetenv("SPA_PLUGIN_DIR"), QByteArray("/opt/spa"));
  }

  // mpv really gives up on PipeWire before the point where it may hang, and lists the others.
  void mpvGoesOnWithoutIt() {
    look();
    QVERIFY(keptOut());
    const auto listDevices = [](mpv_handle* mpv) {
      char* list = mpv_get_property_string(mpv, "audio-device-list");
      const QByteArray out(list);
      mpv_free(list);
      return out;
    };
    for (int i = 0; i < 100; ++i) {  // without look(), about one in 200 hangs on a busy machine
      mpv_handle* mpv = mpv_create();
      QVERIFY(mpv);
      const auto end = qScopeGuard([mpv] { mpv_terminate_destroy(mpv); });
      mpv_set_option_string(mpv, "vo", "null");
      mpv_set_option_string(mpv, "load-scripts", "no");
      QCOMPARE(mpv_initialize(mpv), 0);
      const QByteArray list = listDevices(mpv);
      QVERIFY2(list.contains("\"auto\""), list.constData());
      QVERIFY2(!list.contains("pipewire/"), list.constData());
    }
  }
};

QTEST_GUILESS_MAIN(PipeWireTest)
#include "test_pipewire.moc"
