// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Screenshots.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

#include "core/ScreenshotName.h"

namespace chobi {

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
  QString path = folder;
  if (path.isEmpty()) {
    path = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (path.isEmpty()) path = QDir::homePath();
    path += QStringLiteral("/Chobi");
  }
  if (!QDir().mkpath(path)) return {};
  for (int attempt = 1; attempt < 1000; ++attempt) {
    const QString name =
        QString::fromStdString(core::screenshotFileName(title, seconds, attempt));
    QFile file(path + QLatin1Char('/') + name);
    if (file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return file.fileName();
    if (!file.exists()) return {};  // the folder is read-only, the disk is full...
  }
  return {};
}

}  // namespace chobi
