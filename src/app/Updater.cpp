// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Updater.h"

#include <cstdio>

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "core/Version.h"

namespace chobi {
namespace {

// Enable with QT_LOGGING_RULES="chobi.update=true" when diagnosing update problems.
Q_LOGGING_CATEGORY(lcUpdate, "chobi.update", QtWarningMsg)

constexpr int kTimeoutMs = 20000;
constexpr qint64 kMaxManifestBytes = 256 * 1024;  // the real one is about 1 KB
constexpr char kDownloadFolder[] = "Chobi-update-";
constexpr qint64 kKeepDownloadSeconds = 24 * 60 * 60;
constexpr char kDefaultManifestUrl[] =
    "https://github.com/dev-taosif-net/chobi/releases/latest/download/update.json";
constexpr char kReleasesPage[] = "https://github.com/dev-taosif-net/chobi/releases/latest";

QString platformAssetKey() {
#if defined(Q_OS_WIN)
  return QStringLiteral("windows-x64-setup");
#elif defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
  return QStringLiteral("linux-x86_64-appimage");
#else
  return QString();
#endif
}

}  // namespace

Updater::Config Updater::defaultConfig() {
  Config c;
  c.currentVersion = QStringLiteral(CHOBI_VERSION);
  c.publicKey = updatePublicKey();
  c.assetKey = platformAssetKey();
  c.releasesPage = QUrl(QString::fromLatin1(kReleasesPage));
  // Forks and the end-to-end test point this elsewhere; a manifest still has to carry a
  // valid signature from the built-in key, so this is not a way to inject updates.
  const QString override = qEnvironmentVariable("CHOBI_UPDATE_MANIFEST_URL");
  c.manifestUrl = QUrl(override.isEmpty() ? QString::fromLatin1(kDefaultManifestUrl) : override);

#if defined(CHOBI_DISABLE_UPDATER)
  c.kind = InstallKind::Disabled;  // distribution packages update through their own channel
  return c;
#endif
  if (c.publicKey.size() != 32) {
    c.kind = InstallKind::Disabled;  // this build has no release key (local/dev build)
    return c;
  }

  c.kind = InstallKind::Manual;
#if defined(Q_OS_LINUX)
  const QString appImage = qEnvironmentVariable("APPIMAGE");
  if (!appImage.isEmpty() && QFileInfo(appImage).isFile() &&
      QFileInfo(QFileInfo(appImage).absolutePath()).isWritable()) {
    c.kind = InstallKind::AppImage;
    c.appImagePath = QFileInfo(appImage).absoluteFilePath();
  }
#elif defined(Q_OS_WIN)
  // The installer drops this marker; the portable zip doesn't have it.
  if (QFileInfo::exists(QCoreApplication::applicationDirPath() +
                        QStringLiteral("/chobi-install.ini"))) {
    c.kind = InstallKind::WindowsInstaller;
    c.downloadDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
  }
#endif
  return c;
}

Updater::Updater(Config config, QObject* parent) : QObject(parent), config_(std::move(config)) {}

Updater::~Updater() { cancel(); }

bool Updater::canInstallInApp() const {
  return config_.kind == InstallKind::AppImage || config_.kind == InstallKind::WindowsInstaller;
}

QNetworkAccessManager* Updater::network() {
  if (!network_) network_ = new QNetworkAccessManager(this);
  return network_;
}

QNetworkReply* Updater::get(const QUrl& url) {
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("Chobi/") + config_.currentVersion);
  request.setTransferTimeout(kTimeoutMs);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);  // GitHub redirects to its CDN
  return network()->get(request);
}

// A server that never stops sending must not fill the memory.
void Updater::limitSize(QNetworkReply* reply, qint64 bytes) {
  connect(reply, &QNetworkReply::downloadProgress, reply, [reply, bytes](qint64 received, qint64) {
    if (received > bytes) reply->abort();
  });
}

void Updater::check(bool userInitiated) {
  if (!enabled()) return;
  if (manifestReply_ || signatureReply_) {
    userInitiated_ = userInitiated_ || userInitiated;  // the check under way answers the user
    return;
  }
  if (downloadReply_) return;  // its answer could replace the release that is being installed
  userInitiated_ = userInitiated;
  qCInfo(lcUpdate) << "checking" << config_.manifestUrl.toString() << "current"
                   << config_.currentVersion;
  manifestData_.clear();
  signatureData_.clear();
  checkError_.clear();
  manifestReply_ = get(config_.manifestUrl);
  signatureReply_ = get(QUrl(config_.manifestUrl.toString() + QStringLiteral(".sig")));
  for (QNetworkReply* reply : {manifestReply_.data(), signatureReply_.data()}) {
    limitSize(reply, kMaxManifestBytes);
    connect(reply, &QNetworkReply::finished, this, &Updater::onCheckReplyFinished);
  }
}

void Updater::onCheckReplyFinished() {
  auto* reply = qobject_cast<QNetworkReply*>(sender());
  if (!reply) return;
  if (reply->error() != QNetworkReply::NoError && checkError_.isEmpty()) {
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    // HTTP/2 has no reason phrase, so errorString() alone can end in "server replied: ".
    checkError_ = status > 0 ? tr("HTTP %1").arg(status) : reply->errorString();
  }
  (reply == manifestReply_ ? manifestData_ : signatureData_) = reply->readAll();
  reply->deleteLater();
  if (reply == manifestReply_) manifestReply_.clear();
  if (reply == signatureReply_) signatureReply_.clear();
  if (manifestReply_ || signatureReply_) return;  // wait for the other one

  if (!checkError_.isEmpty()) {
    qCInfo(lcUpdate) << "check failed:" << checkError_;
    emit checkFailed(checkError_, userInitiated_);
    return;
  }
  if (!verifyManifestSignature(manifestData_, signatureData_, config_.publicKey)) {
    qCWarning(lcUpdate) << "manifest signature does not verify; ignoring it";
    emit checkFailed(tr("the update information is not signed by the Chobi release key"),
                     userInitiated_);
    return;
  }
  QString error;
  std::optional<UpdateManifest> manifest = parseManifest(manifestData_, &error);
  if (!manifest) {
    emit checkFailed(error, userInitiated_);
    return;
  }
  if (!core::isNewerVersion(manifest->version.toStdString(), config_.currentVersion.toStdString())) {
    latest_.reset();
    qCInfo(lcUpdate) << "up to date; latest release is" << manifest->version;
    emit upToDate(userInitiated_);
    return;
  }
  latest_ = std::move(manifest);
  qCInfo(lcUpdate) << "update available:" << latest_->version;
  emit updateAvailable(latest_->version, userInitiated_);
}

void Updater::install() {
  if (!latest_ || downloadReply_) return;
  if (!canInstallInApp() || !latest_->assets.contains(config_.assetKey)) {
    QDesktopServices::openUrl(latest_->notesUrl.isValid() ? latest_->notesUrl
                                                          : config_.releasesPage);
    return;
  }
  startDownload();
}

void Updater::startDownload() {
  asset_ = latest_->assets.value(config_.assetKey);
  QString target;
  if (config_.kind == InstallKind::AppImage) {
    // Same directory as the AppImage, so the final rename is atomic.
    const QFileInfo app(config_.appImagePath);
    target = app.absolutePath() + QStringLiteral("/.") + app.fileName() + QStringLiteral(".update");
  } else {
    // A new folder with a random name, only for this user. An installer loads libraries that lie
    // next to it, and any program may put files into the shared temporary folder.
    QDir().mkpath(config_.downloadDir);
    QTemporaryDir folder(config_.downloadDir + QLatin1Char('/') + QLatin1String(kDownloadFolder) +
                         QStringLiteral("XXXXXX"));
    if (!folder.isValid()) {
      emit installFailed(tr("cannot write %1").arg(config_.downloadDir));
      return;
    }
    folder.setAutoRemove(false);  // the installer runs from here after Chobi has quit
    installerDir_ = folder.path();
    target = folder.filePath(QStringLiteral("Chobi-setup.exe"));
  }

  delete downloadFile_;
  downloadFile_ = new QFile(target);
  if (!downloadFile_->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    abortDownload(tr("cannot write %1").arg(target));
    return;
  }
  downloadHash_.reset();
  downloadedBytes_ = 0;

  qCInfo(lcUpdate) << "downloading" << asset_.url.toString() << "to" << target;
  downloadReply_ = get(asset_.url);
  connect(downloadReply_, &QNetworkReply::readyRead, this, [this] {
    if (!saveChunk(downloadReply_->readAll())) downloadReply_->abort();  // ends in finished()
  });
  connect(downloadReply_, &QNetworkReply::downloadProgress, this,
          [this](qint64 received, qint64 total) {
            emit downloadProgress(received, total > 0 ? total : asset_.size);
          });
  connect(downloadReply_, &QNetworkReply::finished, this, &Updater::onDownloadFinished);
}

// The checksum is of what arrived, so what can't be saved (a full disk) has to be noticed here.
bool Updater::saveChunk(const QByteArray& chunk) {
  downloadedBytes_ += chunk.size();
  if (downloadedBytes_ > asset_.size) return false;
  downloadHash_.addData(chunk);
  return downloadFile_->write(chunk) == chunk.size();
}

void Updater::onDownloadFinished() {
  QNetworkReply* reply = downloadReply_;
  downloadReply_.clear();
  if (!reply || !downloadFile_) return;
  reply->deleteLater();
  const bool complete = reply->error() == QNetworkReply::NoError;
  if (complete) saveChunk(reply->readAll());
  if (!downloadFile_->flush() || downloadFile_->error() != QFileDevice::NoError) {
    abortDownload(tr("cannot write %1: %2").arg(downloadFile_->fileName(),
                                                downloadFile_->errorString()));
    return;
  }
  if (!complete && downloadedBytes_ <= asset_.size) {
    abortDownload(reply->errorString());
    return;
  }
  downloadFile_->close();
  if (downloadedBytes_ != asset_.size || downloadHash_.result().toHex() != asset_.sha256) {
    abortDownload(tr("the download is corrupt (size or checksum mismatch)"));
    return;
  }
  const QString path = downloadFile_->fileName();
  delete downloadFile_;
  downloadFile_ = nullptr;
  finishInstall(path);
}

void Updater::finishInstall(const QString& downloadedPath) {
  if (config_.kind == InstallKind::AppImage) {
    QFile::setPermissions(downloadedPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                              QFile::ReadGroup | QFile::ExeGroup |
                                              QFile::ReadOther | QFile::ExeOther);
    // POSIX rename replaces the old file atomically; the running process keeps its copy.
    const QByteArray from = QFile::encodeName(downloadedPath);
    const QByteArray to = QFile::encodeName(config_.appImagePath);
    if (std::rename(from.constData(), to.constData()) != 0) {
      QFile::remove(downloadedPath);
      emit installFailed(tr("cannot replace %1").arg(config_.appImagePath));
      return;
    }
    emit installed(latest_->version, config_.appImagePath);
    return;
  }

  // Windows: per-user Inno Setup installer, no UAC prompt. It closes and relaunches Chobi.
  const QStringList args = {QStringLiteral("/SILENT"), QStringLiteral("/SUPPRESSMSGBOXES"),
                            QStringLiteral("/NORESTART"), QStringLiteral("/CLOSEAPPLICATIONS")};
  if (!QProcess::startDetached(downloadedPath, args)) {
    discardDownload();
    emit installFailed(tr("cannot start the installer"));
    return;
  }
  installerDir_.clear();  // the installer's now; the next start removes it
  emit installerStarted();
}

void Updater::abortDownload(const QString& message) {
  qCWarning(lcUpdate) << "update failed:" << message;
  discardDownload();
  emit installFailed(message);
}

void Updater::discardDownload() {
  if (downloadFile_) {
    downloadFile_->close();
    downloadFile_->remove();
    delete downloadFile_;
    downloadFile_ = nullptr;
  }
  if (!installerDir_.isEmpty()) QDir(installerDir_).removeRecursively();
  installerDir_.clear();
}

void Updater::removeOldDownloads(const QString& downloadDir, const QDateTime& now) {
  if (downloadDir.isEmpty()) return;
  const QDateTime limit = now.addSecs(-kKeepDownloadSeconds);
  const QDir dir(downloadDir);
  for (const QFileInfo& f :
       dir.entryInfoList({QLatin1String(kDownloadFolder) + QStringLiteral("??????")},
                         QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
    if (f.lastModified() < limit) QDir(f.absoluteFilePath()).removeRecursively();
  }
  // Up to 0.5 the installer went straight into the temporary folder and stayed there.
  // "Chobi-0.5.0-setup.exe" only: a "Chobi-0.5.0-windows-x64-setup.exe" was downloaded by hand.
  static const QRegularExpression ours(QStringLiteral("^Chobi-\\d+\\.\\d+\\.\\d+-setup\\.exe$"));
  for (const QFileInfo& f :
       dir.entryInfoList({QStringLiteral("Chobi-*-setup.exe")}, QDir::Files | QDir::NoSymLinks)) {
    if (ours.match(f.fileName()).hasMatch() && f.lastModified() < limit) {
      QFile::remove(f.absoluteFilePath());
    }
  }
}

void Updater::cancel() {
  for (QNetworkReply* reply : {manifestReply_.data(), signatureReply_.data()}) {
    if (reply) {
      reply->disconnect(this);
      reply->abort();
      reply->deleteLater();
    }
  }
  manifestReply_.clear();
  signatureReply_.clear();
  if (QNetworkReply* reply = downloadReply_) {
    downloadReply_.clear();
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
    discardDownload();
  }
}

}  // namespace chobi
