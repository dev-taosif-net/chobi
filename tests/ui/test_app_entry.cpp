// SPDX-License-Identifier: GPL-3.0-or-later
// Chobi's own entry in the app menu when it runs as an AppImage: what is written, when it is
// offered, and that nothing of anybody else's is touched.
#include <QtTest>

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QPushButton>
#include <QTemporaryDir>

#include "FakeEngine.h"
#include "WaitForBackground.h"
#include "app/AppEntry.h"
#include "app/MainWindow.h"
#include "app/SettingsDialog.h"

using chobi::AppEntry;
using chobi::AppSettings;
using chobi::MainWindow;

namespace {

const QString kDesktopFile = QStringLiteral("/applications/io.github.dev_taosif_net.Chobi.desktop");
const QString kIconFile =
    QStringLiteral("/icons/hicolor/scalable/apps/io.github.dev_taosif_net.Chobi.svg");

QByteArray read(const QString& path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void write(const QString& path, const QByteArray& content) {
  QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
  QFile f(path);
  QVERIFY(f.open(QIODevice::WriteOnly));
  f.write(content);
}

QByteArray valueOf(const QByteArray& entry, const QByteArray& key) {
  for (const QByteArray& line : entry.split('\n')) {
    if (line.startsWith(key + '=')) return line.mid(key.size() + 1);
  }
  return {};
}

}  // namespace

class AppEntryTest : public QObject {
  Q_OBJECT

 private:
  std::unique_ptr<QTemporaryDir> dir_;
  AppEntry::Places places_;
  std::unique_ptr<FakeEngine> engine_;
  std::unique_ptr<MainWindow> window_;
  std::shared_ptr<chobi::SettingsStore> store_;

  QString entry() const { return places_.userData + kDesktopFile; }

  void openWindow(const QString& video = {}) {
    window_.reset();  // it uses the engine
    engine_ = std::make_unique<FakeEngine>();
    store_ = std::make_shared<chobi::SettingsStore>(dir_->filePath("settings.ini"));
    MainWindow::Services services;
    services.settingsStore = store_;
    services.settings = store_->load();
    services.appEntry = std::make_shared<AppEntry>(places_);
    window_ = std::make_unique<MainWindow>(engine_.get(), new QWidget, services);
    window_->show();
    if (!video.isEmpty()) window_->openLocation(video);
    settle();
  }

  void settle() {
    QTest::qWait(20);
    waitForBackground();
    QTest::qWait(20);
  }

  void answer(const QString& button) {
    for (QPushButton* b : window_->findChildren<QPushButton*>()) {
      if (b->isVisible() && b->text() == button) {
        QTest::mouseClick(b, Qt::LeftButton);
        settle();
        return;
      }
    }
    QFAIL(qPrintable("no button " + button));
  }

 private slots:
  void init() {
    dir_ = std::make_unique<QTemporaryDir>();
    places_ = {dir_->filePath("Chobi.AppImage"), dir_->filePath("shipped"), dir_->filePath("user"),
               {dir_->filePath("system")}};
    write(places_.appImage, "x");
    write(places_.shipped + kDesktopFile,
          read(QStringLiteral(CHOBI_LINUX_FILES "/io.github.dev_taosif_net.Chobi.desktop")));
    write(places_.shipped + kIconFile,
          read(QStringLiteral(CHOBI_LINUX_FILES "/io.github.dev_taosif_net.Chobi.svg")));
  }

  void cleanup() {
    window_.reset();
    engine_.reset();
    waitForBackground();
  }

  void addsAndRemoves() {
    AppEntry e(places_);
    QVERIFY(e.isPossible());
    QVERIFY(!e.exists());
    QVERIFY(e.add());
    QVERIFY(e.exists());
    QVERIFY(e.isPossible());
    const QByteArray written = read(entry());
    QCOMPARE(valueOf(written, "Exec"), '"' + places_.appImage.toUtf8() + "\" -- %U");
    QCOMPARE(valueOf(written, "TryExec"), places_.appImage.toUtf8());
    QCOMPARE(valueOf(written, "StartupNotify"), QByteArray("true"));
    QVERIFY(valueOf(written, "MimeType").contains("video/x-matroska;"));
    QCOMPARE(read(places_.userData + kIconFile), read(places_.shipped + kIconFile));
    e.remove();
    QVERIFY(!e.exists());
    QVERIFY(!QFile::exists(entry()));
    QVERIFY(!QFile::exists(places_.userData + kIconFile));
  }

  // The quoting rules of the Desktop Entry Specification.
  void awkwardPaths() {
    const QByteArray shipped = "[Desktop Entry]\nExec=chobi -- %U\n";
    const auto exec = [&](const QString& path) {
      return valueOf(AppEntry::entryFor(shipped, path), "Exec");
    };
    QCOMPARE(exec("/home/a b/ছবি.AppImage"), QByteArray("\"/home/a b/ছবি.AppImage\" -- %U"));
    QCOMPARE(exec("/a/100%U.AppImage"), QByteArray("env \"/a/100%%U.AppImage\" -- %U"));
    QCOMPARE(exec("/a/$x`y\"z"), QByteArray("\"/a/\\\\$x\\\\`y\\\\\"z\" -- %U"));
    QCOMPARE(exec("/a/b\\c"), QByteArray("\"/a/b\\\\\\\\c\" -- %U"));
    // Nothing in a name can add a line of its own.
    QCOMPARE(AppEntry::entryFor(shipped, "/a/b\nExec=evil").count("\nExec="), 1);
  }

  void followsTheFile() {
    QVERIFY(AppEntry(places_).add());
    places_.appImage = dir_->filePath("Moved.AppImage");
    AppEntry moved(places_);
    moved.followAppImage();
    QVERIFY(valueOf(read(entry()), "Exec").contains("Moved.AppImage"));
    moved.remove();
    moved.followAppImage();  // the user took it away: it stays away
    QVERIFY(!QFile::exists(entry()));
  }

  void leavesOthersAlone_data() {
    QTest::addColumn<QString>("place");
    QTest::addColumn<bool>("sameName");
    QTest::newRow("package") << "system" << true;
    QTest::newRow("made by the user") << "user" << true;
    QTest::newRow("AppImageLauncher") << "user" << false;
  }
  void leavesOthersAlone() {
    QFETCH(QString, place);
    QFETCH(bool, sameName);
    const QString path = dir_->filePath(place) + (sameName ? kDesktopFile
                                                           : "/applications/appimagekit_1.desktop");
    const QByteArray theirs = "[Desktop Entry]\nExec=" + places_.appImage.toUtf8() + "\n";
    write(path, theirs);
    AppEntry e(places_);
    QVERIFY(!e.isPossible());
    QVERIFY(!e.exists());
    QVERIFY(!e.add());
    e.remove();
    e.followAppImage();
    QCOMPARE(read(path), theirs);
    openWindow();
    QVERIFY(window_->updateBarText().isEmpty());
  }

  void onlyAsAnAppImage() {
    places_.appImage.clear();
    QVERIFY(!AppEntry(places_).isPossible());
    QVERIFY(!AppEntry(places_).add());
  }

  void offeredOnceAndAdded() {
    openWindow();
    QVERIFY(window_->updateBarText().contains("app menu"));
    answer("Add");
    QVERIFY(window_->updateBarText().isEmpty());
    QVERIFY(AppEntry(places_).exists());
    QVERIFY2(window_->osdText().contains("app menu"), qPrintable(window_->osdText()));
    AppEntry(places_).remove();
    openWindow();
    QVERIFY(window_->updateBarText().isEmpty());
  }

  void noIsRemembered() {
    openWindow();
    answer("No, thanks");
    QVERIFY(!AppEntry(places_).exists());
    openWindow();
    QVERIFY(window_->updateBarText().isEmpty());
  }

  void neverOverAVideo() {
    const QString video = dir_->filePath("a.mkv");
    write(video, "x");
    openWindow(video);
    QVERIFY(window_->updateBarText().isEmpty());
    openWindow();
    QVERIFY(!window_->updateBarText().isEmpty());
    window_->openLocation(video);
    QVERIFY(window_->updateBarText().isEmpty());
    QVERIFY(!store_->load().appEntryOffered);  // not answered yet
  }

  void inTheSettings() {
    openWindow();
    for (bool wanted : {true, false}) {
      bool seen = false;
      QTimer::singleShot(100, window_.get(), [&] {
        auto* dialog = window_->findChild<chobi::SettingsDialog*>();
        QVERIFY(dialog);
        auto* box = dialog->findChild<QCheckBox*>("appEntry");
        seen = box && box->isVisible() && box->isChecked() != wanted;
        if (box) box->setChecked(wanted);
        dialog->accept();
      });
      window_->openSettings();
      settle();
      QVERIFY(seen);
      QCOMPARE(AppEntry(places_).exists(), wanted);
    }
  }
};

QTEST_MAIN(AppEntryTest)
#include "test_app_entry.moc"
