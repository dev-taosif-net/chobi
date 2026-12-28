// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/BijoySubtitles.h"

#include <atomic>
#include <optional>
#include <string_view>

#include <QFile>
#include <QTemporaryDir>

#include "app/MediaPath.h"
#include "core/Bijoy.h"
#include "core/Language.h"

namespace chobi {
namespace {

constexpr qint64 kMaxSize = 4 * 1024 * 1024;                // no subtitles are that long
constexpr std::string_view kFont = "Anek Bangla SemiBold";  // comes with Chobi

std::optional<core::SubtitleKind> kindOf(const QString& path) {
  const QString suffix = lowerSuffix(path);
  if (suffix == QLatin1String("srt")) return core::SubtitleKind::Srt;
  if (suffix == QLatin1String("vtt")) return core::SubtitleKind::Vtt;
  if (suffix == QLatin1String("ass") || suffix == QLatin1String("ssa")) {
    return core::SubtitleKind::Ass;
  }
  return std::nullopt;
}

}  // namespace

QString unicodeCopy(const QString& subtitle, const std::string& language) {
  const std::optional<core::SubtitleKind> kind = kindOf(subtitle);
  if (!kind || (!core::isUnknownLanguage(language) && !core::sameLanguage(language, "bn")))
    return {};
  QFile file(subtitle);
  if (file.size() > kMaxSize || !file.open(QIODevice::ReadOnly)) return {};
  const QByteArray data = file.read(kMaxSize);
  const std::optional<std::string> text = core::convertBijoySubtitles(
      std::string_view(data.constData(), static_cast<std::size_t>(data.size())), *kind, kFont);
  if (!text) return {};

  static const QTemporaryDir folder;
  static std::atomic<int> count{0};
  if (!folder.isValid()) return {};
  const QString path =
      folder.filePath(QStringLiteral("%1.%2").arg(++count).arg(lowerSuffix(subtitle)));
  QFile copy(path);
  const auto size = static_cast<qint64>(text->size());
  if (!copy.open(QIODevice::WriteOnly) || copy.write(text->data(), size) != size) return {};
  return path;
}

}  // namespace chobi
