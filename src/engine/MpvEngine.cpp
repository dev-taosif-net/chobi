// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/MpvEngine.h"

#include <mpv/client.h>

#if MPV_CLIENT_API_VERSION < MPV_MAKE_VERSION(2, 3)
#error "Chobi needs libmpv from mpv 0.38 or newer (client API 2.3)"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>

#include "core/AudioChoice.h"
#include "core/Language.h"
#include "core/MediaFormats.h"
#include "core/Text.h"
#include "engine/ClipWriter.h"
#include "engine/Thumbnailer.h"

namespace chobi {
namespace {

enum PropertyId : std::uint64_t {
  kTimePos = 1,
  kDuration,
  kPause,
  kVolume,
  kMute,
  kSpeed,
  kTrackList,
  kSubVisibility,
  kEofReached,
  kPausedForCache,
  kMediaTitle,
  kHwdecCurrent,
  kOsdDimensions,
  kSubDelay,
  kSubScale,
  kAudioDelay,
  kSeekable,
  kPartiallySeekable,
  kCurrentAo,
  kSubStart,
  kSubEnd,
};

enum ReplyId : std::uint64_t {
  kReplyNone = 0,
  kReplySubAdd = 100,
  kReplyNightMode = 101,
  kReplySubSeek = 102
};
constexpr double kLineReadAhead = 30;  // seconds
constexpr int kLineSeekMs = 300;       // more than mpv needs to begin a seek
constexpr int kLineReadMs = 500;
constexpr int kLineTries = 3;
constexpr std::uint64_t kReplyAudioDevices = (std::uint64_t{1} << 30) + 1;
constexpr std::uint64_t kReplyCurrentAo = (std::uint64_t{1} << 30) + 2;
constexpr std::uint64_t kReplySeeking = (std::uint64_t{1} << 30) + 3;
constexpr std::uint64_t kReplyClipSource = std::uint64_t{1} << 30;  // no playlist entry gets there
constexpr std::uint64_t kReplyScreenshotBase = std::uint64_t{1} << 31;  // + takeScreenshot() serial
constexpr std::uint64_t kReplyLoadBase = std::uint64_t{1} << 32;        // + open() serial

const char* hwdecOption(bool headless) {
  if (headless) return "no";
#if defined(Q_OS_WIN)
  // The OpenGL render API has no zero-copy D3D11 interop without ANGLE, so copy back.
  // A D3D11 render-API surface (mpv >= 0.42) will lift this; see docs/adr/0001.
  return "d3d11va-copy,auto-safe";
#else
  // mpv 0.41 prefers Vulkan hwdec, which the OpenGL render API cannot display.
  return "vaapi,auto-safe";
#endif
}

QString describeLoadError(int error, const QString& detail) {
  QString message;
  switch (error) {
    case MPV_ERROR_UNKNOWN_FORMAT:
      message = QString::fromStdString(core::tr("Unsupported or unrecognized file format."));
      break;
    case MPV_ERROR_LOADING_FAILED:
      message = QString::fromStdString(
          core::tr("The file could not be opened. It may be missing, unreadable, incomplete or "
                   "corrupt."));
      break;
    case MPV_ERROR_NOTHING_TO_PLAY:
      message = QString::fromStdString(
          core::tr("No playable audio or video stream was found. The codec may not be supported by "
                   "this build."));
      break;
    case MPV_ERROR_VO_INIT_FAILED:
      message = QString::fromStdString(core::tr("Video output could not be initialized."));
      break;
    case MPV_ERROR_AO_INIT_FAILED:
      message = QString::fromStdString(core::tr("Audio output could not be initialized."));
      break;
    default:
      message = QString::fromUtf8(mpv_error_string(error));
      break;
  }
  if (!detail.isEmpty()) message += QStringLiteral("\n(") + detail + QLatin1Char(')');
  return message;
}

QString nodeString(const mpv_node& n) {
  return n.format == MPV_FORMAT_STRING ? QString::fromUtf8(n.u.string) : QString();
}

std::vector<core::Track> parseTrackList(const mpv_node& root) {
  std::vector<core::Track> out;
  if (root.format != MPV_FORMAT_NODE_ARRAY) return out;
  for (int i = 0; i < root.u.list->num; ++i) {
    const mpv_node& item = root.u.list->values[i];
    if (item.format != MPV_FORMAT_NODE_MAP) continue;
    core::Track t;
    bool typeKnown = false;
    for (int j = 0; j < item.u.list->num; ++j) {
      const QByteArray key(item.u.list->keys[j]);
      const mpv_node& v = item.u.list->values[j];
      const bool flag = v.format == MPV_FORMAT_FLAG && v.u.flag != 0;
      if (key == "id" && v.format == MPV_FORMAT_INT64) {
        t.id = v.u.int64;
      } else if (key == "type") {
        const QString type = nodeString(v);
        typeKnown = true;
        if (type == QLatin1String("audio")) {
          t.type = core::TrackType::Audio;
        } else if (type == QLatin1String("sub")) {
          t.type = core::TrackType::Subtitle;
        } else if (type == QLatin1String("video")) {
          t.type = core::TrackType::Video;
        } else {
          typeKnown = false;
        }
      } else if (key == "title") {
        t.title = nodeString(v).toStdString();
      } else if (key == "lang") {
        t.language = nodeString(v).toStdString();
      } else if (key == "codec") {
        t.codec = nodeString(v).toStdString();
      } else if (key == "demux-channel-count" && v.format == MPV_FORMAT_INT64) {
        t.channels = static_cast<int>(v.u.int64);
      } else if (key == "external-filename") {
        t.externalFile = nodeString(v).toStdString();
      } else if (key == "ff-index" && v.format == MPV_FORMAT_INT64) {
        t.streamIndex = static_cast<int>(v.u.int64);
      } else if (key == "default") {
        t.isDefault = flag;
      } else if (key == "forced") {
        t.forced = flag;
      } else if (key == "external") {
        t.external = flag;
      } else if (key == "selected") {
        t.selected = flag;
      } else if (key == "main-selection" && v.format == MPV_FORMAT_INT64) {
        t.secondary = v.u.int64 == 1;
      } else if (key == "hearing-impaired") {
        t.hearingImpaired = flag;
      } else if (key == "albumart") {
        t.albumArt = flag;
      }
    }
    // mpv calls both of two subtitles selected.
    t.secondary = t.secondary && t.selected && t.type == core::TrackType::Subtitle;
    if (t.secondary) t.selected = false;
    if (typeKnown && t.id > 0) out.push_back(std::move(t));
  }
  return out;
}

std::vector<core::Chapter> parseChapterList(const mpv_node& node) {
  std::vector<core::Chapter> out;
  if (node.format != MPV_FORMAT_NODE_ARRAY) return out;
  for (int i = 0; i < node.u.list->num; ++i) {
    const mpv_node& item = node.u.list->values[i];
    if (item.format != MPV_FORMAT_NODE_MAP) continue;
    core::Chapter c;
    for (int j = 0; j < item.u.list->num; ++j) {
      const QByteArray key(item.u.list->keys[j]);
      const mpv_node& v = item.u.list->values[j];
      if (key == "title") c.title = nodeString(v).toStdString();
      if (c.title == "(unnamed)") c.title.clear();  // mpv's word for a Matroska chapter without one
      if (key == "time" && v.format == MPV_FORMAT_DOUBLE && std::isfinite(v.u.double_)) {
        c.start = std::max(0.0, v.u.double_);
      }
    }
    out.push_back(std::move(c));
  }
  std::stable_sort(out.begin(), out.end(), [](const core::Chapter& a, const core::Chapter& b) {
    return a.start < b.start;
  });
  // Damaged MP4 chapter lists repeat an entry.
  out.erase(std::unique(out.begin(), out.end(),
                        [](const core::Chapter& a, const core::Chapter& b) {
                          return a.start == b.start && a.title == b.title;
                        }),
            out.end());
  return out;
}

std::vector<core::AudioDevice> parseAudioDevices(const mpv_node& node) {
  std::vector<core::AudioDevice> out;
  if (node.format != MPV_FORMAT_NODE_ARRAY) return out;
  for (int i = 0; i < node.u.list->num; ++i) {
    const mpv_node& item = node.u.list->values[i];
    if (item.format != MPV_FORMAT_NODE_MAP) continue;
    core::AudioDevice d;
    for (int j = 0; j < item.u.list->num; ++j) {
      const QByteArray key(item.u.list->keys[j]);
      if (key == "name") d.id = nodeString(item.u.list->values[j]).toStdString();
      if (key == "description") d.name = nodeString(item.u.list->values[j]).toStdString();
    }
    if (d.name.empty()) d.name = d.id;
    if (d.id == "auto") continue;  // the system's: always offered
    if (!d.id.empty()) out.push_back(std::move(d));
  }
  return out;
}

// Whether to treat this as one video and nothing else. mpv goes by what is inside a file, so a
// "Film.mkv" that is really a playlist would make it contact whatever server the file names. Files
// that say they are something else (.m3u8, .zip) and streams still work as before.
bool selfContained(const std::string& pathOrUrl) {
  if (pathOrUrl.find("://") != std::string::npos) return false;
  const std::size_t dot = pathOrUrl.rfind('.');
  return dot != std::string::npos &&
         core::isVideoExtension(core::toLowerAscii(std::string_view(pathOrUrl).substr(dot + 1)));
}

// What night mode does to the sound. Above -35 dB only a quarter of the loudness stays, then
// everything goes up by 15 dB; the limiter takes the peaks that come before the compressor reacts.
// All channels move together, or the sound would wander between the speakers.
// Not FFmpeg's dynaudnorm: it holds back 1.4 s of sound, which mpv replaces by seeking when the
// filter goes, so switching it off froze the picture. This holds back 5 ms.
// The filters are named one by one, not as one lavfi=[graph]: only then does mpv refuse them right
// away if its FFmpeg lacks one. A graph would fail with the next file, and take its sound along.
QByteArray nightModeFilters(double volumeBoost) {
  // mpv mixes surround sound down to stereo and applies the volume boost after its filters. Leave
  // room for both, or they would clip.
  const QByteArray limit = QByteArray::number(-6 - volumeBoost, 'f', 1);
  return "acompressor=threshold=-35dB:ratio=4:knee=6dB:attack=20:release=400:makeup=15dB:"
         "link=maximum:detection=rms,"
         "alimiter=limit=" + limit + "dB:attack=5:release=100:level=false";
}

// Colour and background. How high they are is up to placeSubtitles().
std::vector<std::pair<const char*, QByteArray>> subtitleLookOptions(
    const core::SubtitleLook& look) {
  const QByteArray box = core::kSubtitleBackgrounds[look.background].color;
  return {{"sub-color", core::kSubtitleColors[look.color].value},
          {"sub-border-style", box.isEmpty() ? "outline-and-shadow" : "background-box"},
          {"sub-back-color", box.isEmpty() ? QByteArray("#00000000") : box}};
}

// mpv keeps some options as float: 1.1 comes back as 1.10000002384.
double withoutFloatNoise(double v) { return std::round(v * 1000) / 1000; }

// Margins are the black around the picture, or negative for what is cut off there.
MpvEngine::Picture parsePicture(const mpv_node& dimensions) {
  if (dimensions.format != MPV_FORMAT_NODE_MAP) return {};
  double width = 0, height = 0, par = 1, window = 0, bottom = 0;
  for (int i = 0; i < dimensions.u.list->num; ++i) {
    const QByteArray key(dimensions.u.list->keys[i]);
    const mpv_node& v = dimensions.u.list->values[i];
    const double value = v.format == MPV_FORMAT_INT64    ? static_cast<double>(v.u.int64)
                         : v.format == MPV_FORMAT_DOUBLE ? v.u.double_
                                                         : 0;
    if (key == "w") width += value;
    if (key == "ml" || key == "mr") width -= value;
    if (key == "h") {
      window = value;
      height += value;
    }
    if (key == "mb") bottom = value;
    if (key == "mt" || key == "mb") height -= value;
    if (key == "par" && value > 0) par = value;
  }
  if (width <= 0 || height <= 0) return {};
  return {width * par / height, window / height, std::max(0.0, -bottom / height)};
}

}  // namespace

MpvEngine::MpvEngine(const Options& options, QObject* parent)
    : PlayerEngine(parent),
      verboseLog_(options.verboseLog),
      fontsDir_(options.fontsDir.toUtf8()),
      subtitleFont_(options.subtitleFont.toUtf8()),
      nightModeFilter_(options.nightModeFilter) {
  mpv_ = mpv_create();
  if (!mpv_) {
    initError_ = QStringLiteral("mpv_create() failed (is LC_NUMERIC set to \"C\"?)");
    return;
  }

  auto set = [this](const char* name, const QByteArray& value) {
    const int rc = mpv_set_option_string(mpv_, name, value.constData());
    if (rc < 0 && verboseLog_) {
      std::fprintf(stderr, "[chobi] option %s=%s: %s\n", name, value.constData(),
                   mpv_error_string(rc));
    }
  };

  set("config", "no");
  set("vo", options.headless ? "null" : "libmpv");
  if (options.headless) set("ao", "null");
  set("hwdec", hwdecOption(options.headless));
  set("idle", "yes");
  set("keep-open", "yes");
  set("volume-max", "100");
  // mpv keeps this across files; only a new session needs it set explicitly.
  state_.volume = qBound(0.0, options.initialVolume, 100.0);
  set("volume", QByteArray::number(state_.volume, 'f', 1));
  // We discover subtitles ourselves (strict matching, off the UI thread) and never scan for
  // external audio or cover art.
  set("sub-auto", "no");
  set("audio-file-auto", "no");
  set("cover-art-auto", "no");
  set("sub-codepage", "auto");
  // No input handling, scripts, OSC or youtube-dl helper processes inside the engine.
  set("input-default-bindings", "no");
  set("input-vo-keyboard", "no");
  set("osc", "no");
  set("load-scripts", "no");
  set("ytdl", "no");
  // mpv's own scripts for its key bindings and on-screen menus, which Chobi doesn't have. Each one
  // costs a thread, a Lua interpreter and startup time. "load-scripts" doesn't cover them; mpv
  // versions that don't know one of these ignore it.
  for (const char* script :
       {"load-stats-overlay", "load-console", "load-osd-console", "load-auto-profiles",
        "load-select", "load-positioning", "load-commands", "load-context-menu"}) {
    set(script, "no");
  }
  set("terminal", "no");
  // Bounded demuxer cache for local files and streams.
  set("demuxer-max-bytes", "64MiB");
  set("demuxer-max-back-bytes", "16MiB");
  set("audio-client-name", "Chobi");
  // The GUI thread renders with BLOCK_FOR_TARGET_TIME=0 so it never sleeps inside mpv;
  // mpv's docs pair that with a zero timing offset to keep A/V sync exact.
  if (!options.headless) set("video-timing-offset", "0");
  if (!options.preferredLanguages.isEmpty()) {
    set("slang", options.preferredLanguages.join(QLatin1Char(',')).toUtf8());
  }
  state_.subtitleScale = options.initialSubtitleScale;
  set("sub-scale", QByteArray::number(state_.subtitleScale, 'f', 3));
  state_.subtitleLook = options.initialSubtitleLook;
  for (const auto& [name, value] : subtitleLookOptions(state_.subtitleLook)) set(name, value);
  if (!options.initialAudioDevice.empty()) {
    state_.audioDevice = options.initialAudioDevice;
    set("audio-device", QByteArray::fromStdString(state_.audioDevice));
    set("audio-fallback-to-null", "yes");  // see setAudioDevice()
  }
  // Styled (ASS) subtitles: the size applies to dialogue, not to signs placed over the picture.
  // mpv's default since 0.39; 0.38 scaled the signs too, away from what they label.
  set("sub-ass-override", "scale");
  // Screenshots of 10-bit video would otherwise be 16-bit PNGs: far larger, slower to write, and
  // many programs show them wrong.
  set("screenshot-high-bit-depth", "no");
  if (!fontsDir_.isEmpty()) set("sub-fonts-dir", fontsDir_);
  if (!subtitleFont_.isEmpty()) set("sub-font", subtitleFont_);

  // Must happen before the render context exists: not render-thread safe.
  mpv_request_log_messages(mpv_, options.verboseLog ? "v" : "warn");

  mpv_observe_property(mpv_, kTimePos, "time-pos", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, kDuration, "duration", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, kPause, "pause", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv_, kVolume, "volume", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, kMute, "mute", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv_, kSpeed, "speed", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, kTrackList, "track-list", MPV_FORMAT_NONE);
  mpv_observe_property(mpv_, kSeekable, "seekable", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv_, kPartiallySeekable, "partially-seekable", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv_, kSubVisibility, "sub-visibility", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv_, kSubDelay, "sub-delay", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, kSubScale, "sub-scale", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, kAudioDelay, "audio-delay", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, kCurrentAo, "current-ao", MPV_FORMAT_STRING);
  mpv_observe_property(mpv_, kSubStart, "sub-start", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, kSubEnd, "sub-end", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, kEofReached, "eof-reached", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv_, kPausedForCache, "paused-for-cache", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv_, kMediaTitle, "media-title", MPV_FORMAT_STRING);
  mpv_observe_property(mpv_, kHwdecCurrent, "hwdec-current", MPV_FORMAT_STRING);
  mpv_observe_property(mpv_, kOsdDimensions, "osd-dimensions", MPV_FORMAT_NODE);

  mpv_set_wakeup_callback(
      mpv_,
      [](void* ctx) {
        // Called from an mpv thread: coalesce into one queued call on the engine's thread.
        auto* self = static_cast<MpvEngine*>(ctx);
        if (!self->wakeupPending_.exchange(true)) {
          QMetaObject::invokeMethod(self, [self] { self->processEvents(); },
                                    Qt::QueuedConnection);
        }
      },
      this);

  lineTimer_.setSingleShot(true);
  connect(&lineTimer_, &QTimer::timeout, this, &MpvEngine::onLineSeekTimeout);
  if (const int rc = mpv_initialize(mpv_); rc < 0) {
    initError_ = QStringLiteral("mpv_initialize() failed: ") + QString::fromUtf8(mpv_error_string(rc));
    mpv_set_wakeup_callback(mpv_, nullptr, nullptr);
    mpv_terminate_destroy(mpv_);
    mpv_ = nullptr;
    return;
  }
  // "-1" up to mpv 0.39; there "no" means square pixels. From 0.40 on "-2" or "no", and "-1" is
  // deprecated. The value it starts with is right everywhere.
  if (char* value = mpv_get_property_string(mpv_, "video-aspect-override")) {
    fileAspect_ = value;
    mpv_free(value);
  }
}

MpvEngine::~MpvEngine() {
  // A clip that isn't finished is lost.
  clip_.reset();
  stopThumbnails();
  if (clipOrder_) QFile::remove(clipOrder_->target);
  if (!mpv_) return;
  mpv_set_wakeup_callback(mpv_, nullptr, nullptr);
  mpv_terminate_destroy(mpv_);  // finishes writing screenshots
  mpv_ = nullptr;
  // One taken right before quitting may have come too late for a picture.
  for (const auto& [serial, path] : pendingScreenshots_) {
    if (QFileInfo(path).size() == 0) QFile::remove(path);
  }
}

void MpvEngine::processEvents() {
  wakeupPending_.store(false);
  while (mpv_) {
    const mpv_event* event = mpv_wait_event(mpv_, 0);
    if (event->event_id == MPV_EVENT_NONE) break;
    handleEvent(*event);
  }
  showSubtitleLine();
}

void MpvEngine::handleEvent(const mpv_event& event) {
  switch (event.event_id) {
    case MPV_EVENT_PROPERTY_CHANGE:
      handleProperty(event.reply_userdata, *static_cast<const mpv_event_property*>(event.data));
      break;
    case MPV_EVENT_START_FILE:
      currentEntry_ = static_cast<const mpv_event_start_file*>(event.data)->playlist_entry_id;
      // Entries older than the one starting now were replaced before they ever played.
      pendingByEntry_.erase(pendingByEntry_.begin(), pendingByEntry_.lower_bound(currentEntry_));
      state_.loaded = false;
      forgetTracks();
      forgetSubtitleLine();
      pickedSubtitle_.reset();
      // After several quick open()s, files that are replaced already may still start.
      switchingFile_ = currentEntry_ != openedEntry_;
      lastLogError_.clear();
      setChapters({});
      emit fileStarted();
      break;
    case MPV_EVENT_FILE_LOADED:
      if (switchingFile_) break;  // about to be replaced
      state_.loaded = true;
      // Only the video had to be self-contained: an .idx subtitle needs the .sub next to it.
      setFlag("access-references", true);
      attachSubtitles(currentEntry_);
      askForTracks();
      mpv_get_property_async(mpv_, static_cast<std::uint64_t>(currentEntry_), "chapter-list",
                             MPV_FORMAT_NODE);
      emit fileLoaded();
      break;
    case MPV_EVENT_GET_PROPERTY_REPLY:
      if (event.reply_userdata == kReplyClipSource) {
        const auto* property = static_cast<const mpv_event_property*>(event.data);
        startClip(event.error >= 0 && property->format == MPV_FORMAT_STRING
                      ? QByteArray(*static_cast<char* const*>(property->data))
                      : QByteArray());
        break;
      }
      if (event.reply_userdata == kReplySeeking) {
        const auto* property = static_cast<const mpv_event_property*>(event.data);
        if (audioDeviceGone_ && event.error >= 0 && property->format == MPV_FORMAT_FLAG &&
            !*static_cast<const int*>(property->data)) {
          audioDeviceFailed();
        }
        break;
      }
      if (event.reply_userdata == kReplyAudioDevices) {
        const auto* property = static_cast<const mpv_event_property*>(event.data);
        audioDevices_ = event.error >= 0 && property->format == MPV_FORMAT_NODE
                            ? parseAudioDevices(*static_cast<const mpv_node*>(property->data))
                            : std::vector<core::AudioDevice>();
        break;
      }
      if (event.reply_userdata == kReplyCurrentAo) {  // asked for after the list
        const auto* property = static_cast<const mpv_event_property*>(event.data);
        emit audioDevicesListed(audioDevices_,
                                event.error >= 0 && property->format == MPV_FORMAT_STRING
                                    ? *static_cast<char* const*>(property->data)
                                    : "");
        break;
      }
      if (event.error >= 0 && state_.loaded &&
          event.reply_userdata == static_cast<std::uint64_t>(currentEntry_)) {
        const auto& property = *static_cast<const mpv_event_property*>(event.data);
        if (std::strcmp(property.name, "chapter-list") != 0) {
          const bool first = !std::exchange(state_.tracksKnown, true);
          setTracks(property);
          if (first) avoidCommentary();
        } else if (property.format == MPV_FORMAT_NODE) {
          setChapters(parseChapterList(*static_cast<const mpv_node*>(property.data)));
        }
      }
      break;
    case MPV_EVENT_SEEK:
      if (lineSeek_ == LineSeek::Asked) {
        lineSeek_ = LineSeek::Moving;
        lineTimer_.stop();
      }
      break;
    case MPV_EVENT_PLAYBACK_RESTART:
      if (lineSeek_ == LineSeek::Moving) startLineSeek();
      if (audioDeviceGone_) audioDeviceFailed();
      emit playbackRestarted();
      break;
    case MPV_EVENT_END_FILE: {
      const auto* end = static_cast<const mpv_event_end_file*>(event.data);
      state_.loaded = false;
      forgetTracks();
      setChapters({});
      emit fileEnded();
      if (end->reason == MPV_END_FILE_REASON_ERROR && !switchingFile_) {  // else nobody asks any more
        emit fileFailed(describeLoadError(end->error, lastLogError_));
      }
      break;
    }
    case MPV_EVENT_LOG_MESSAGE: {
      const auto* msg = static_cast<const mpv_event_log_message*>(event.data);
      if (verboseLog_) std::fprintf(stderr, "[mpv/%s] %s: %s", msg->prefix, msg->level, msg->text);
      const QString line = QString::fromUtf8(msg->text).trimmed();
      if (msg->log_level <= MPV_LOG_LEVEL_ERROR && !line.isEmpty()) lastLogError_ = line;
      if (line.startsWith(QLatin1String("Failed to initialize a decoder")) ||
          line.startsWith(QLatin1String("Could not open codec"))) {
        emit warningRaised(QString::fromStdString(
            core::tr("A stream uses a codec this build cannot decode: %1", {line.toStdString()})));
      }
      // The filter is there but doesn't work.
      if (state_.nightMode && (line.startsWith(QLatin1String("Audio filter initialized failed")) ||
                               line.startsWith(QLatin1String("Disabling filter")))) {
        nightModeFailed();
      }
      break;
    }
    case MPV_EVENT_SET_PROPERTY_REPLY:
      if (event.error < 0 && event.reply_userdata == kReplyNightMode && state_.nightMode) {
        nightModeFailed();
      }
      break;
    case MPV_EVENT_COMMAND_REPLY:
      if (event.reply_userdata >= kReplyLoadBase) {
        onLoadReply(event.reply_userdata - kReplyLoadBase, event.error,
                    static_cast<const mpv_event_command*>(event.data)->result);
      } else if (event.reply_userdata >= kReplyScreenshotBase) {
        const auto it = pendingScreenshots_.find(event.reply_userdata - kReplyScreenshotBase);
        if (it == pendingScreenshots_.end()) break;
        const QString path = it->second;
        pendingScreenshots_.erase(it);
        emit screenshotFinished(path, event.error >= 0);
      } else if (event.reply_userdata == kReplySubSeek) {
        if (lineSeek_ == LineSeek::Asked) lineTimer_.start(kLineSeekMs);
      } else if (event.reply_userdata == kReplySubAdd) {
        if (event.error < 0) {
          emit warningRaised(QString::fromStdString(core::tr("Could not load the subtitle file.")));
        } else if (pickedSubtitle_ && !switchingFile_ && state_.loaded) {
          // mpv loads several at the same time, and the one that is on by default may come last.
          applySubtitle(*pickedSubtitle_);
        }
      }
      break;
    default:
      break;
  }
}

void MpvEngine::handleProperty(std::uint64_t id, const mpv_event_property& p) {
  const bool hasDouble = p.format == MPV_FORMAT_DOUBLE;
  const double d = hasDouble ? *static_cast<const double*>(p.data) : 0.0;
  const bool flag = p.format == MPV_FORMAT_FLAG && *static_cast<const int*>(p.data) != 0;
  const QString str = p.format == MPV_FORMAT_STRING
                          ? QString::fromUtf8(*static_cast<char* const*>(p.data))
                          : QString();

  switch (id) {
    case kTimePos:
      if (d != state_.position) {  // unavailable (no file) reads as 0
        state_.position = d;
        emit positionChanged(d);
      }
      break;
    case kDuration:
      if (d != state_.duration) {
        state_.duration = d;
        emit durationChanged(d);
      }
      break;
    case kPause:
      if (stepping_ && !flag) break;
      stepping_ = false;
      if (flag != state_.paused) {
        state_.paused = flag;
        emit pausedChanged(flag);
      }
      break;
    case kVolume:
      if (hasDouble && d != state_.volume) {
        state_.volume = d;
        emit volumeChanged(d);
      }
      break;
    case kMute:
      if (flag != state_.muted) {
        state_.muted = flag;
        emit mutedChanged(flag);
      }
      break;
    case kSpeed:
      if (hasDouble && d != state_.speed) {
        state_.speed = d;
        emit speedChanged(d);
      }
      break;
    case kTrackList:
      if (state_.loaded) askForTracks();
      break;
    case kSeekable:
    case kPartiallySeekable:
      (id == kSeekable ? seekable_ : partiallySeekable_) = flag;
      state_.seekable = seekable_ && !partiallySeekable_;
      break;
    case kSubVisibility:
      if (flag != state_.subtitlesVisible) {
        state_.subtitlesVisible = flag;
        emit subtitlesVisibleChanged(flag);
      }
      break;
    case kSubDelay:
      if (const double v = withoutFloatNoise(d); hasDouble && v != state_.subtitleDelay) {
        state_.subtitleDelay = v;
        emit subtitleDelayChanged(v);
      }
      break;
    case kAudioDelay:
      if (const double v = withoutFloatNoise(d); hasDouble && v != state_.audioDelay) {
        state_.audioDelay = v;
        emit audioDelayChanged(v);
      }
      break;
    case kSubScale:
      if (const double v = withoutFloatNoise(d); hasDouble && v != state_.subtitleScale) {
        state_.subtitleScale = v;
        emit subtitleScaleChanged(v);
      }
      break;
    case kCurrentAo:
      audioDeviceGone_ = !state_.audioDevice.empty() && p.format == MPV_FORMAT_STRING &&
                         std::strcmp(*static_cast<char* const*>(p.data), "null") == 0;
      // Given another device while it starts playback (also after a seek), mpv opens none at all
      // until the next seek. So that waits for MPV_EVENT_PLAYBACK_RESTART, unless it came already.
      if (audioDeviceGone_) {
        mpv_get_property_async(mpv_, kReplySeeking, "seeking", MPV_FORMAT_FLAG);
      }
      break;
    // Two reports for one line: only together do they say where it is. See processEvents().
    case kSubStart:
      lineStart_ = hasDouble ? d : -1;
      break;
    case kSubEnd:
      lineEnd_ = hasDouble ? d : -1;
      break;
    case kEofReached:
      if (flag != state_.eofReached) {
        state_.eofReached = flag;
        emit eofReachedChanged(flag);
      }
      break;
    case kPausedForCache:
      if (flag != state_.buffering) {
        state_.buffering = flag;
        emit bufferingChanged(flag);
      }
      break;
    case kMediaTitle:
      state_.mediaTitle = str.toStdString();
      emit mediaTitleChanged(str);
      break;
    case kOsdDimensions:
      if (p.format == MPV_FORMAT_NODE) {
        const double before = picture_.aspect;
        picture_ = parsePicture(*static_cast<const mpv_node*>(p.data));
        placeSubtitles();
        if (picture_.aspect != before) emit videoAspectChanged();
      }
      break;
    case kHwdecCurrent: {
      const QString hw = str == QLatin1String("no") ? QString() : str;
      state_.hwdec = hw.toStdString();
      emit hwdecChanged(hw);
      break;
    }
    default:
      break;
  }
}

// What is observed only says that something changed. A report with the tracks in it doesn't tell
// which file it is about, and one about the file before may still be on its way.
void MpvEngine::askForTracks() {
  mpv_get_property_async(mpv_, static_cast<std::uint64_t>(currentEntry_), "track-list",
                         MPV_FORMAT_NODE);
}

void MpvEngine::forgetTracks() {
  state_.tracksKnown = false;
  if (!tracks_.empty()) setTracks({});
}

void MpvEngine::setTracks(const mpv_event_property& trackList) {
  tracks_ = trackList.format == MPV_FORMAT_NODE
                ? parseTrackList(*static_cast<const mpv_node*>(trackList.data))
                : std::vector<core::Track>();
  const bool cover = std::any_of(tracks_.begin(), tracks_.end(),
                                 [](const core::Track& t) { return t.selected && t.albumArt; });
  if (cover != coverShown_) {
    coverShown_ = cover;
    placePicture();
  }
  placeSubtitles();
  emit tracksChanged();
}

void MpvEngine::command(std::initializer_list<const char*> args, std::uint64_t replyId) {
  if (!mpv_) return;
  std::vector<const char*> argv(args);
  argv.push_back(nullptr);
  mpv_command_async(mpv_, replyId, argv.data());
}

void MpvEngine::setFlag(const char* name, bool value) {
  if (!mpv_) return;
  int v = value ? 1 : 0;
  mpv_set_property_async(mpv_, kReplyNone, name, MPV_FORMAT_FLAG, &v);
}

void MpvEngine::setDouble(const char* name, double value) {
  if (!mpv_) return;
  mpv_set_property_async(mpv_, kReplyNone, name, MPV_FORMAT_DOUBLE, &value);
}

void MpvEngine::setString(const char* name, const char* value) {
  if (!mpv_) return;
  mpv_set_property_async(mpv_, kReplyNone, name, MPV_FORMAT_STRING, &value);
}

void MpvEngine::open(const std::string& pathOrUrl, double startSeconds,
                     std::vector<core::SubtitleFile> subtitles) {
  if (!mpv_) return;
  stopThumbnails();
  thumbnailsFailed_ = false;
  openedSource_ = pathOrUrl;
  const std::uint64_t serial = ++openSerial_;
  // Older opens that mpv hasn't acknowledged yet are superseded by this one.
  pendingBySerial_.clear();
  if (!subtitles.empty()) pendingBySerial_[serial] = std::move(subtitles);

  // Named-argument form: no escaping of the path or the per-file options is needed.
  const QByteArray start = QByteArray::number(startSeconds, 'f', 3);
  const bool withStart = startSeconds > 0 && std::isfinite(startSeconds);

  char* optionKeys[2];
  mpv_node optionValues[2];
  mpv_node_list optionList{0, optionValues, optionKeys};
  const auto addOption = [&](const char* name, const char* value) {
    optionKeys[optionList.num] = const_cast<char*>(name);
    optionValues[optionList.num].format = MPV_FORMAT_STRING;
    optionValues[optionList.num].u.string = const_cast<char*>(value);
    ++optionList.num;
  };
  if (withStart) addOption("start", start.constData());
  if (selfContained(pathOrUrl)) addOption("access-references", "no");

  char* keys[] = {const_cast<char*>("name"), const_cast<char*>("url"), const_cast<char*>("flags"),
                  const_cast<char*>("index"), const_cast<char*>("options")};
  mpv_node values[5];
  values[0].format = MPV_FORMAT_STRING;
  values[0].u.string = const_cast<char*>("loadfile");
  values[1].format = MPV_FORMAT_STRING;
  values[1].u.string = const_cast<char*>(pathOrUrl.c_str());
  values[2].format = MPV_FORMAT_STRING;
  values[2].u.string = const_cast<char*>("replace");
  values[3].format = MPV_FORMAT_INT64;
  values[3].u.int64 = -1;
  values[4].format = MPV_FORMAT_NODE_MAP;
  values[4].u.list = &optionList;
  mpv_node_list args{5, values, keys};
  mpv_node cmd;
  cmd.format = MPV_FORMAT_NODE_MAP;
  cmd.u.list = &args;
  mpv_command_node_async(mpv_, kReplyLoadBase + serial, &cmd);  // copies everything
  // mpv keeps "pause" across files, and keep-open sets it at the end of each one, so the next
  // video would open paused. After loadfile: before it, a file at its end would pause again.
  setPaused(false);
  switchingFile_ = true;
  openedEntry_ = -1;
  if (dropAudioPick_) {
    // Also after loadfile, or the old file would be heard switching back.
    setString("aid", "auto");
    dropAudioPick_ = false;
  }
  // The same for a second subtitle, or the next file would show whatever has its number there.
  setString("secondary-sid", "no");
  // It keeps "sub-delay" too, which corrected the previous video's subtitles.
  setSubtitleDelay(0);
  setLoop(-1, -1);
  setAspectRatio(0);
  setZoom(1);
  setRotation(0);
  setBrightness(0);
  setContrast(0);
  setDeinterlace(false);

  if (state_.eofReached) {
    state_.eofReached = false;
    emit eofReachedChanged(false);
  }
}

void MpvEngine::onLoadReply(std::uint64_t serial, int error, const mpv_node& result) {
  std::int64_t entry = -1;
  if (error >= 0 && result.format == MPV_FORMAT_NODE_MAP) {
    for (int i = 0; i < result.u.list->num; ++i) {
      const mpv_node& v = result.u.list->values[i];
      if (std::strcmp(result.u.list->keys[i], "playlist_entry_id") == 0 &&
          v.format == MPV_FORMAT_INT64) {
        entry = v.u.int64;
      }
    }
  }
  if (serial == openSerial_) {
    openedEntry_ = entry;
    // Normally the reply precedes start-file; handle the reverse order too.
    if (entry < 0 || entry == currentEntry_) switchingFile_ = false;
  }

  auto it = pendingBySerial_.find(serial);
  if (it == pendingBySerial_.end()) return;
  std::vector<core::SubtitleFile> subs = std::move(it->second);
  pendingBySerial_.erase(it);
  if (entry < 0) return;
  pendingByEntry_[entry] = std::move(subs);
  if (entry == currentEntry_ && state_.loaded) attachSubtitles(currentEntry_);
}

void MpvEngine::attachSubtitles(std::int64_t entryId) {
  auto it = pendingByEntry_.find(entryId);
  if (it == pendingByEntry_.end()) return;
  for (const core::SubtitleFile& s : it->second) {
    addSubtitleFile(s.path, s.select, s.title, s.language);
  }
  pendingByEntry_.erase(it);
}

void MpvEngine::stop() {
  stopThumbnails();
  command({"stop"});
}

void MpvEngine::setPaused(bool paused) {
  stepping_ = false;
  if (paused != state_.paused) {
    state_.paused = paused;
    emit pausedChanged(paused);
  }
  setFlag("pause", paused);
}

void MpvEngine::seekAbsolute(double seconds, bool exact) {
  const QByteArray target = QByteArray::number(seconds, 'f', 3);
  command({"seek", target.constData(), exact ? "absolute+exact" : "absolute+keyframes"});
  // A stream may refuse to go there: then it is still where it was.
  if (state_.seekable) state_.position = seconds;
  emit positionChanged(state_.position);
}

void MpvEngine::seekRelative(double deltaSeconds) {
  // Exactly what mpv's default `RIGHT seek 5` binding sends. With hr-seek=default a relative
  // seek is a keyframe seek (rounded forward when seeking forward), so mpv never decodes from
  // a keyframe up to the target. An exact seek did, which took 110-350 ms per press on a
  // movie with 10 s keyframe gaps, against about 25 ms here.
  const QByteArray delta = QByteArray::number(deltaSeconds, 'f', 3);
  command({"seek", delta.constData(), "relative"});
}

void MpvEngine::setVolume(double volume) {
  if (volume != state_.volume) {
    state_.volume = volume;
    emit volumeChanged(volume);
  }
  setDouble("volume", volume);
}

void MpvEngine::setMuted(bool muted) {
  if (muted != state_.muted) {
    state_.muted = muted;
    emit mutedChanged(muted);
  }
  setFlag("mute", muted);
}

void MpvEngine::setSpeed(double speed) {
  if (speed != state_.speed) {
    state_.speed = speed;
    emit speedChanged(speed);
  }
  setDouble("speed", speed);
}

void MpvEngine::stepFrame(bool forward) {
  if (switchingFile_ || !state_.loaded) return;
  // mpv leaves the pause for this and comes back to it.
  stepping_ = state_.paused;
  command({forward ? "frame-step" : "frame-back-step"});
}

void MpvEngine::setAudioDelay(double seconds) {
  if (seconds != state_.audioDelay) {
    state_.audioDelay = seconds;
    emit audioDelayChanged(seconds);
  }
  setDouble("audio-delay", seconds);
}

void MpvEngine::setAudioLanguage(const std::string& language) {
  audioLanguage_ = language;
  QByteArray codes;
  for (const std::string& code : core::languageCodes(language)) {
    if (!codes.isEmpty()) codes += ',';
    codes += code.c_str();
  }
  setString("alang", codes.constData());
}

// Runs once per loaded file. mpv's "alang" can't tell a commentary from the film's own audio.
void MpvEngine::avoidCommentary() {
  if (audioLanguage_.empty() || dropAudioPick_) return;  // the latter: just picked by the user
  const std::int64_t id = core::replacementForCommentary(tracks_, audioLanguage_);
  if (id > 0) setString("aid", QByteArray::number(static_cast<qlonglong>(id)).constData());
}

void MpvEngine::setChapters(std::vector<core::Chapter> chapters) {
  if (chapters.empty() && chapters_.empty()) return;
  chapters_ = std::move(chapters);
  emit chaptersChanged();
}

void MpvEngine::selectAudioTrack(std::int64_t id) {
  // mpv applies "aid" to the next file too, and only drops it for a different track layout if
  // it really switched tracks. So a pick that changes nothing, or one meant for the file being
  // replaced, could start the next file with the wrong track or without sound.
  if (switchingFile_ || !state_.loaded) return;
  for (const core::Track& t : tracks_) {
    if (t.type == core::TrackType::Audio && t.id == id && t.selected) return;
  }
  dropAudioPick_ = !core::pickMayCarryOver(tracks_, id, audioLanguage_);
  const QByteArray value = QByteArray::number(static_cast<qlonglong>(id));
  setString("aid", value.constData());
  for (core::Track& t : tracks_) {
    if (t.type == core::TrackType::Audio) t.selected = t.id == id;
  }
  emit tracksChanged();
}

void MpvEngine::selectSubtitleTrack(std::int64_t id) {
  if (id > 0) {
    // As in selectAudioTrack(): such a pick would only take subtitles away from the next file.
    if (switchingFile_ || !state_.loaded) return;
    for (const core::Track& t : tracks_) {
      if (t.type == core::TrackType::Subtitle && t.id == id && t.selected) {
        pickedSubtitle_ = id;
        return;
      }
    }
  }
  pickedSubtitle_ = id;
  applySubtitle(id);
}

void MpvEngine::applySubtitle(std::int64_t id) {
  // First: mpv doesn't take one track for both.
  if (std::any_of(tracks_.begin(), tracks_.end(),
                  [id](const core::Track& t) { return t.secondary && (id <= 0 || t.id == id); })) {
    setString("secondary-sid", "no");
    for (core::Track& t : tracks_) t.secondary = false;
  }
  const QByteArray value = id > 0 ? QByteArray::number(static_cast<qlonglong>(id)) : "no";
  setString("sid", value.constData());
  for (core::Track& t : tracks_) {
    if (t.type == core::TrackType::Subtitle) t.selected = t.id == id;
  }
  emit tracksChanged();
}

void MpvEngine::selectSecondSubtitle(std::int64_t id) {
  if (switchingFile_ || !state_.loaded) return;
  const auto wanted = std::find_if(tracks_.begin(), tracks_.end(), [id](const core::Track& t) {
    return t.type == core::TrackType::Subtitle && t.id == id;
  });
  if (id > 0 && (wanted == tracks_.end() || wanted->selected || core::isPictureSubtitle(*wanted))) {
    return;
  }
  const QByteArray value = id > 0 ? QByteArray::number(static_cast<qlonglong>(id)) : "no";
  setString("secondary-sid", value.constData());
  for (core::Track& t : tracks_) {
    t.secondary = t.type == core::TrackType::Subtitle && id > 0 && t.id == id;
  }
  emit tracksChanged();
}

void MpvEngine::setSubtitlesVisible(bool visible) {
  if (visible != state_.subtitlesVisible) {
    state_.subtitlesVisible = visible;
    emit subtitlesVisibleChanged(visible);
  }
  setFlag("sub-visibility", visible);
  setFlag("secondary-sub-visibility", visible);
}

void MpvEngine::setSubtitleDelay(double seconds) {
  if (seconds != state_.subtitleDelay) {
    state_.subtitleDelay = seconds;
    emit subtitleDelayChanged(seconds);
  }
  setDouble("sub-delay", seconds);
  setDouble("secondary-sub-delay", seconds);
}

void MpvEngine::setSubtitleScale(double scale) {
  if (scale != state_.subtitleScale) {
    state_.subtitleScale = scale;
    emit subtitleScaleChanged(scale);
  }
  setDouble("sub-scale", scale);
}

void MpvEngine::setSubtitleLook(const core::SubtitleLook& look) {
  if (look == state_.subtitleLook) return;
  state_.subtitleLook = look;
  for (const auto& [name, value] : subtitleLookOptions(look)) setString(name, value.constData());
  placeSubtitles();
  emit subtitleLookChanged();
}

void MpvEngine::seekSubtitleLine(int step) {
  if (switchingFile_ || !state_.loaded) return;
  // Of subtitles inside a video mpv knows only what it has read, by itself one second ahead.
  // "demuxer-max-bytes" still limits it.
  if (!std::exchange(readsAhead_, true)) setDouble("demuxer-readahead-secs", kLineReadAhead);
  lineStepsWaiting_ += step;
  if (lineSeek_ == LineSeek::Idle) startLineSeek();
}

void MpvEngine::startLineSeek() {
  lineSteps_ = std::exchange(lineStepsWaiting_, 0);
  lineTries_ = 0;
  if (lineSteps_ == 0) return endLineSeek();
  askForLine();
}

void MpvEngine::askForLine() {
  lineSeek_ = LineSeek::Asked;
  ++lineTries_;
  command({"sub-seek", QByteArray::number(lineSteps_).constData()}, kReplySubSeek);
}

// mpv went nowhere: it knows no such line, or hasn't read that far yet.
void MpvEngine::onLineSeekTimeout() {
  if (lineSeek_ == LineSeek::Reading) return askForLine();
  const bool inVideo = std::any_of(tracks_.begin(), tracks_.end(), [](const core::Track& t) {
    return t.type == core::TrackType::Subtitle && t.selected && !t.external;
  });
  if (!inVideo || lineSteps_ < 0 || lineTries_ >= kLineTries) {
    const bool forward = lineSteps_ > 0;
    endLineSeek();
    emit subtitleLineMissing(forward);
    return;
  }
  lineSeek_ = LineSeek::Reading;
  lineTimer_.start(kLineReadMs);
  // While paused mpv takes in what it has read only when it shows a frame.
  if (state_.paused) command({"seek", "0", "relative+exact"});
}

void MpvEngine::endLineSeek() {
  lineSeek_ = LineSeek::Idle;
  lineStepsWaiting_ = 0;
  lineTimer_.stop();
}

// The line stays known when it is over: that is when the user wants to hear it again. mpv's times
// are those in the subtitles, without the delay.
void MpvEngine::showSubtitleLine() {
  if (lineStart_ < 0 || lineEnd_ <= lineStart_ || switchingFile_ || !state_.loaded) return;
  const double start = std::max(0.0, lineStart_ + state_.subtitleDelay);
  const double end = lineEnd_ + state_.subtitleDelay;
  if (end <= start || (start == state_.lineStart && end == state_.lineEnd)) return;
  state_.lineStart = start;
  state_.lineEnd = end;
  emit subtitleLineChanged();
}

void MpvEngine::forgetSubtitleLine() {
  state_.lineStart = state_.lineEnd = -1;
  endLineSeek();
}

void MpvEngine::addSubtitleFile(const std::string& path, bool select, const std::string& title,
                                const std::string& language) {
  if (select) pickedSubtitle_.reset();  // from now on it is this one
  const char* flags = select ? "select" : "auto";
  if (language.empty()) {
    command({"sub-add", path.c_str(), flags, title.c_str()}, kReplySubAdd);
  } else {
    command({"sub-add", path.c_str(), flags, title.c_str(), language.c_str()}, kReplySubAdd);
  }
}

void MpvEngine::setLoop(double start, double end) {
  // mpv keeps this across files: a section of the one being replaced would repeat in the next.
  if (start >= 0 && (switchingFile_ || !state_.loaded)) return;
  if (start != state_.loopStart || end != state_.loopEnd) {
    state_.loopStart = start;
    state_.loopEnd = end;
    emit loopChanged(start, end);
  }
  // With one end missing mpv would take the file's own, and repeat before the user asked for it.
  const bool both = start >= 0 && end >= 0;
  const auto time = [both](double s) {
    return both ? QByteArray::number(s, 'f', 3) : QByteArray("no");
  };
  setString("ab-loop-a", time(start).constData());
  setString("ab-loop-b", time(end).constData());
}

void MpvEngine::setFillScreen(bool fill) {
  if (fill != state_.fillScreen) {
    state_.fillScreen = fill;
    emit fillScreenChanged(fill);
  }
  placePicture();
}

void MpvEngine::placePicture() {
  setDouble("panscan", state_.fillScreen && !coverShown_ ? 1 : 0);  // no edges off a cover
  setDouble("video-zoom", std::log2(state_.zoom));
  // Styled subtitles belong to the picture and would be cut off with it. This keeps the dialogue
  // inside the window, as plain text always is; signs stay where they are in the picture.
  setFlag("sub-ass-force-margins", state_.fillScreen || state_.zoom > 1);
}

void MpvEngine::setAspectRatio(double ratio) {
  if (ratio != state_.aspectRatio) {
    state_.aspectRatio = ratio;
    emit aspectRatioChanged(ratio);
  }
  setString("video-aspect-override",
            (ratio > 0 ? QByteArray::number(ratio, 'f', 6) : fileAspect_).constData());
}

void MpvEngine::setZoom(double zoom) {
  if (zoom != state_.zoom) {
    state_.zoom = zoom;
    emit zoomChanged(zoom);
  }
  placePicture();
}

void MpvEngine::setRotation(int degrees) {
  if (degrees != state_.rotation) {
    state_.rotation = degrees;
    stopThumbnails();  // those lie on their side now
    emit rotationChanged(degrees);
  }
  setString("video-rotate", QByteArray::number(degrees).constData());
}

void MpvEngine::setBrightness(int level) {
  if (level != state_.brightness) {
    state_.brightness = level;
    emit brightnessChanged(level);
  }
  setString("brightness", QByteArray::number(level).constData());
}

void MpvEngine::setContrast(int level) {
  if (level != state_.contrast) {
    state_.contrast = level;
    emit contrastChanged(level);
  }
  setString("contrast", QByteArray::number(level).constData());
}

void MpvEngine::setDeinterlace(bool on) {
  if (on != state_.deinterlace) {
    state_.deinterlace = on;
    emit deinterlaceChanged(on);
  }
  setString("deinterlace", on ? "yes" : "no");
}

void MpvEngine::setAudioDevice(const std::string& id) {
  if (id == state_.audioDevice) return;
  state_.audioDevice = id;
  audioDeviceGone_ = false;
  // If it can't be opened, mpv would give up the audio track. This way it only falls silent, says
  // so (current-ao), and goes on elsewhere as soon as it is told to.
  setString("audio-fallback-to-null", id.empty() ? "no" : "yes");
  setString("audio-device", id.empty() ? "auto" : id.c_str());
  emit audioDeviceChanged();
}

// Unplugged since it was chosen, for example.
void MpvEngine::audioDeviceFailed() {
  setAudioDevice({});
  emit warningRaised(QString::fromStdString(
      core::tr("The chosen audio device can't be used. The sound goes to the system's.")));
}

// Not observed: mpv would then keep watching the system's devices all the time.
void MpvEngine::requestAudioDevices() {
  if (!mpv_) return;
  mpv_get_property_async(mpv_, kReplyAudioDevices, "audio-device-list", MPV_FORMAT_NODE);
  mpv_get_property_async(mpv_, kReplyCurrentAo, "current-ao", MPV_FORMAT_STRING);
}

void MpvEngine::setVolumeBoost(double decibels) {
  if (decibels != state_.volumeBoost) {
    state_.volumeBoost = decibels;
    emit volumeBoostChanged(decibels);
  }
  setDouble("volume-gain", decibels);
  if (state_.nightMode) applyNightMode();
}

void MpvEngine::setNightMode(bool on) {
  if (on != state_.nightMode) {
    state_.nightMode = on;
    emit nightModeChanged(on);
  }
  applyNightMode();
}

void MpvEngine::applyNightMode() {
  if (!mpv_) return;
  QByteArray filters;
  if (state_.nightMode) {
    filters = nightModeFilter_.isEmpty() ? nightModeFilters(state_.volumeBoost) : nightModeFilter_;
  }
  const char* value = filters.constData();
  mpv_set_property_async(mpv_, kReplyNightMode, "af", MPV_FORMAT_STRING, &value);
}

void MpvEngine::nightModeFailed() {
  setNightMode(false);
  emit warningRaised(
      QString::fromStdString(core::tr("Night mode doesn't work with this build of FFmpeg.")));
}

void MpvEngine::takeScreenshot(const std::string& path) {
  const std::uint64_t serial = ++screenshotSerial_;
  pendingScreenshots_[serial] = QString::fromStdString(path);
  command({"screenshot-to-file", path.c_str(), state_.subtitlesVisible ? "subtitles" : "video"},
          kReplyScreenshotBase + serial);
}

void MpvEngine::saveClip(const std::string& path, double start, double end) {
  const QString target = QString::fromStdString(path);
  if (clip_ || clipOrder_ || switchingFile_ || !state_.loaded || !(end > start)) {
    emit clipFinished(target, false);
    return;
  }
  clipOrder_ = ClipOrder{target, start, end, currentEntry_, state_, tracks_};
  // Not what open() got: that may be a playlist, and one of its videos is playing.
  mpv_get_property_async(mpv_, kReplyClipSource, "path", MPV_FORMAT_STRING);
}

void MpvEngine::startClip(const QByteArray& source) {
  if (!clipOrder_) return;
  const ClipOrder order = *std::exchange(clipOrder_, std::nullopt);
  if (source.isEmpty() || order.entry != currentEntry_) {
    emit clipFinished(order.target, false);
    return;
  }
  ClipWriter::Request request;
  request.source = source;
  request.selfContained = selfContained(source.toStdString());
  request.target = order.target;
  request.start = order.start;
  request.end = order.end;
  request.subtitleDelay = order.state.subtitleDelay;
  request.subtitleScale = order.state.subtitleScale;
  request.subtitleLook = subtitleLookOptions(order.state.subtitleLook);
  request.subtitlePosition = 100 - order.state.subtitleLook.lift;
  request.rotation = order.state.rotation;
  request.deinterlace = order.state.deinterlace;
  request.fontsDir = fontsDir_;
  request.subtitleFont = subtitleFont_;
  request.verboseLog = verboseLog_;
  // Ordered as soon as the file was open: by now they are known.
  for (const core::Track& t : order.state.tracksKnown ? order.tracks : tracks_) {
    if (!t.selected && !t.secondary) continue;
    if (t.type == core::TrackType::Audio) request.audioTrack = t.id;
    if (t.type != core::TrackType::Subtitle || !order.state.subtitlesVisible) continue;
    ClipWriter::Subtitle& subtitle = t.secondary ? request.secondSubtitle : request.subtitle;
    if (!t.external) {
      subtitle.track = t.id;
      continue;
    }
    // Its number would be another one there: the clip gets the files it shows only.
    subtitle.file = QByteArray::fromStdString(t.externalFile);
    subtitle.stream = t.streamIndex;
  }
  clip_ = std::make_unique<ClipWriter>(std::move(request));
  connect(clip_.get(), &ClipWriter::progress, this, &MpvEngine::clipProgress);
  connect(clip_.get(), &QThread::finished, this, [this] {
    const std::unique_ptr<ClipWriter> done = std::move(clip_);
    emit clipFinished(done->target(), done->saved());
  });
  clip_->start(QThread::LowPriority);
}

void MpvEngine::cancelClip() {
  if (clip_) clip_->cancel();
  if (clipOrder_) clipOrder_->entry = -1;  // answered as soon as mpv has
}

void MpvEngine::requestThumbnail(double seconds, const QSize& box) {
  // Only for what is surely one local video: any other source could make it contact servers again.
  if (thumbnailsFailed_ || switchingFile_ || !state_.loaded || box.isEmpty() ||
      !std::isfinite(seconds) || !selfContained(openedSource_)) {
    emit thumbnailReady(seconds, QImage());
    return;
  }
  if (thumbnailer_ && thumbnailer_->request(seconds, box)) return;
  stopThumbnails();
  thumbnailer_ = new Thumbnailer(QByteArray::fromStdString(openedSource_), state_.rotation, this);
  connect(thumbnailer_, &QThread::finished, thumbnailer_, &QObject::deleteLater);
  connect(thumbnailer_, &Thumbnailer::ready, this, [this](double at, const QImage& picture) {
    thumbnailsFailed_ = picture.isNull();
    emit thumbnailReady(at, picture);
  });
  thumbnailer_->request(seconds, box);
  thumbnailer_->start(QThread::LowPriority);
}

// Doesn't wait: it goes by itself once its mpv is closed, at the latest together with this.
void MpvEngine::stopThumbnails() {
  if (!thumbnailer_) return;
  disconnect(thumbnailer_, &Thumbnailer::ready, this, nullptr);
  thumbnailer_->cancel();
  thumbnailer_ = nullptr;
}

void MpvEngine::setSubtitleCeiling(int percent) {
  if (percent == subtitleCeiling_) return;
  subtitleCeiling_ = percent;
  setDouble("secondary-sub-pos", qBound(0, percent, 100));
}

void MpvEngine::setSubtitleFloor(int percent) {
  percent = qBound(0, percent, 100);
  subtitleFloor_ = percent;
  placeSubtitles();
}

void MpvEngine::placeSubtitles() {
  double position = std::min(subtitleFloor_, 100 - state_.subtitleLook.lift);
  // mpv keeps text inside the window by itself, but not pictures: those move and grow with the
  // video. For them the position counts in heights of the video, which has its bottom cut off.
  if (picture_.cutBottom > 0 &&
      std::any_of(tracks_.begin(), tracks_.end(),
                  [](const core::Track& t) { return t.selected && core::isPictureSubtitle(t); })) {
    position = 100 - (100 - position) * picture_.windowShare - 100 * picture_.cutBottom;
  }
  const QByteArray value = QByteArray::number(std::max(0.0, position), 'f', 2);
  if (value == subtitlePosition_) return;
  subtitlePosition_ = value;
  setString("sub-pos", value.constData());
}

}  // namespace chobi
