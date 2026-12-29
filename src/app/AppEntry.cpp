// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/AppEntry.h"

#include <utility>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace chobi {
namespace {

const QString kId = QStringLiteral("io.github.dev_taosif_net.Chobi");
const QByteArray kMadeHere = QByteArrayLiteral("X-Chobi-AppImage=true");

QByteArray readAll(const QString& path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool write(const QString& path, const QByteArray& content) {
  if (content.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) return false;
  QSaveFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit();
}

// How the Desktop Entry Specification wants a value written.
QString escaped(QString value) {
  return value.replace(QLatin1Char('\\'), QLatin1String("\\\\"))
      .replace(QLatin1Char('\n'), QLatin1String("\\n"))
      .replace(QLatin1Char('\t'), QLatin1String("\\t"))
      .replace(QLatin1Char('\r'), QLatin1String("\\r"));
}

// ... and a program in Exec, which is quoted first.
QString quotedProgram(const QString& path) {
  QString quoted;
  for (const QChar c : path) {
    if (c == QLatin1Char('"') || c == QLatin1Char('`') || c == QLatin1Char('$') ||
        c == QLatin1Char('\\')) {
      quoted += QLatin1Char('\\');
    }
    quoted += c;
    if (c == QLatin1Char('%')) quoted += c;  // else it would stand for the opened files
  }
  // GNOME looks for the program before it makes one % out of two, and would not know this one.
  const QLatin1String through(path.contains(QLatin1Char('%')) ? "env " : "");
  return through + escaped(QLatin1Char('"') + quoted + QLatin1Char('"'));
}

}  // namespace

AppEntry::Places AppEntry::defaultPlaces() {
  Places places;
#ifdef Q_OS_LINUX
  const QString appImage = qEnvironmentVariable("APPIMAGE");
  if (!appImage.isEmpty() && QFileInfo(appImage).isFile()) {
    places.appImage = QFileInfo(appImage).absoluteFilePath();
  }
  places.shipped = QDir::cleanPath(QCoreApplication::applicationDirPath() +
                                   QStringLiteral("/../share"));
  places.userData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  places.systemData = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
  places.systemData.removeAll(places.userData);
#endif
  return places;
}

AppEntry::AppEntry(Places places) : places_(std::move(places)) {}

QString AppEntry::entryPath() const {
  return places_.userData + QStringLiteral("/applications/") + kId + QStringLiteral(".desktop");
}

QString AppEntry::iconPath() const {
  return places_.userData + QStringLiteral("/icons/hicolor/scalable/apps/") + kId +
         QStringLiteral(".svg");
}

bool AppEntry::exists() const { return readAll(entryPath()).contains(kMadeHere); }

bool AppEntry::isPossible() const {
  if (places_.appImage.isEmpty() || places_.userData.isEmpty()) return false;
  if (exists()) return true;
  if (QFileInfo::exists(entryPath())) return false;
  for (const QString& data : places_.systemData) {
    if (QFileInfo::exists(data + QStringLiteral("/applications/") + kId +
                          QStringLiteral(".desktop"))) {
      return false;
    }
  }
  // Tools that take care of every AppImage (AppImageLauncher, Gear Lever) choose other names.
  const QByteArray path = places_.appImage.toUtf8();
  const QDir entries(places_.userData + QStringLiteral("/applications"));
  for (const QString& name : entries.entryList({QStringLiteral("*.desktop")}, QDir::Files)) {
    if (readAll(entries.filePath(name)).contains(path)) return false;
  }
  return true;
}

QByteArray AppEntry::entryFor(const QByteArray& shipped, const QString& path) {
  QByteArray entry;
  for (const QByteArray& line : shipped.split('\n')) {
    if (line.startsWith("Exec=")) {
      const qsizetype space = line.indexOf(' ');  // what follows the program stays
      entry += "TryExec=" + escaped(path).toUtf8() + '\n';
      entry += "Exec=" + quotedProgram(path).toUtf8() +
               (space < 0 ? QByteArray() : line.mid(space)) + '\n';
      entry += kMadeHere + '\n';
    } else if (!line.isEmpty() && !line.startsWith("TryExec=")) {
      entry += line + '\n';
    }
  }
  return entry;
}

bool AppEntry::add() {
  if (!isPossible()) return false;
  const QByteArray shipped = readAll(places_.shipped + QStringLiteral("/applications/") + kId +
                                     QStringLiteral(".desktop"));
  const QByteArray icon = readAll(places_.shipped + QStringLiteral("/icons/hicolor/scalable/apps/") +
                                  kId + QStringLiteral(".svg"));
  if (!shipped.contains("\nExec=") || !write(iconPath(), icon) ||
      !write(entryPath(), entryFor(shipped, places_.appImage))) {
    return false;
  }
  tellDesktop();
  return true;
}

void AppEntry::remove() {
  if (!exists()) return;
  QFile::remove(entryPath());
  QFile::remove(iconPath());
  tellDesktop();
}

void AppEntry::followAppImage() {
  if (places_.appImage.isEmpty() || !exists()) return;
  const QByteArray shipped = readAll(places_.shipped + QStringLiteral("/applications/") + kId +
                                     QStringLiteral(".desktop"));
  if (!shipped.contains("\nExec=")) return;
  if (readAll(entryPath()) != entryFor(shipped, places_.appImage)) add();
}

// "Open with" goes by an index of the file types, which this tool of the desktop writes.
void AppEntry::tellDesktop() const {
  const QString tool = QStandardPaths::findExecutable(QStringLiteral("update-desktop-database"));
  if (tool.isEmpty()) return;
  QProcess process;
  // It belongs to the system, not to the libraries inside the AppImage.
  QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
  environment.remove(QStringLiteral("LD_LIBRARY_PATH"));
  process.setProcessEnvironment(environment);
  process.start(tool, {places_.userData + QStringLiteral("/applications")});
  process.waitForFinished(5000);
}

}  // namespace chobi
