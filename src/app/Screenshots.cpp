// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Screenshots.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

#include "core/ScreenshotName.h"

namespace chobi {
namespace {

// On Windows, mkpath() fails for a folder that another thread or program creates at the same moment.
bool makeFolder(const QString& folder) {
  for (int attempt = 0; attempt < 10; ++attempt) {
    if (QDir().mkpath(folder)) return true;
  }
  return false;
}

// `nameFor` gives the name to try at each attempt, from 1 on.
template <typename NameFor>
QString createFile(QString folder, QStandardPaths::StandardLocation standard, NameFor nameFor) {
  if (folder.isEmpty()) {
    folder = QStandardPaths::writableLocation(standard);
    if (folder.isEmpty()) folder = QDir::homePath();
    folder += QStringLiteral("/Chobi");
  }
  if (!makeFolder(folder)) return {};
  for (int attempt = 1; attempt < 1000; ++attempt) {
    QFile file(folder + QLatin1Char('/') + QString::fromStdString(nameFor(attempt)));
    if (file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return file.fileName();
    if (!file.exists()) return {};  // the folder is read-only, the disk is full...
  }
  return {};
}

}  // namespace

std::string screenshotTitle(const QString& location, bool isLocalFile, const QString& mediaTitle) {
  if (isLocalFile) return QFileInfo(location).completeBaseName().toStdString();
  const QUrl url(location);
  // Without a title of its own, mpv calls a stream by the end of its address.
  if (!mediaTitle.isEmpty() && !location.contains(mediaTitle) &&
      !QUrl::fromPercentEncoding(location.toUtf8()).contains(mediaTitle)) {
    return mediaTitle.toStdString();
  }
  const QString name = QFileInfo(url.fileName()).completeBaseName();
  return (name.isEmpty() ? url.host() : name).toStdString();
}

QString createScreenshotFile(const QString& folder, const std::string& title, double seconds) {
  return createFile(folder, QStandardPaths::PicturesLocation, [&](int attempt) {
    return core::screenshotFileName(title, seconds, attempt);
  });
}

QString createClipFile(const QString& folder, const std::string& title, double start, double end) {
  return createFile(folder, QStandardPaths::MoviesLocation, [&](int attempt) {
    return core::clipFileName(title, start, end, attempt);
  });
}

}  // namespace chobi
