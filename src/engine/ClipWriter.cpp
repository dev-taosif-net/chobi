// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/ClipWriter.h"

#include <mpv/client.h>

#include <algorithm>
#include <cstdio>
#include <utility>

#include <QFile>
#include <QMutexLocker>

namespace chobi {
namespace {

constexpr double kStallSeconds = 3;   // without progress: time to see what is wrong
constexpr double kGiveUpSeconds = 60;  // a slow drive or server gets this long

void setOption(mpv_handle* mpv, const char* name, const QByteArray& value) {
  mpv_set_option_string(mpv, name, value.constData());
}

std::int64_t number(mpv_handle* mpv, const QByteArray& property) {
  std::int64_t value = 0;
  mpv_get_property(mpv, property.constData(), MPV_FORMAT_INT64, &value);
  return value;
}

}  // namespace

ClipWriter::ClipWriter(Request request, QObject* parent)
    : QThread(parent), request_(std::move(request)) {}

ClipWriter::~ClipWriter() {
  cancel();
  wait();
}

void ClipWriter::cancel() {
  cancelled_ = true;
  QMutexLocker lock(&mutex_);
  if (waiting_) mpv_wakeup(waiting_);
}

void ClipWriter::run() {
  saved_ = write();
  if (!saved_) QFile::remove(request_.target);
}

// Unlike MpvEngine's, these handles have no render context and belong to this thread, so it may
// wait for them.
mpv_handle* ClipWriter::create() {
  mpv_handle* mpv = mpv_create();
  if (!mpv) return nullptr;
  for (const char* off : {"config", "load-scripts", "osc", "ytdl", "terminal", "sub-auto",
                          "audio-file-auto", "cover-art-auto", "input-default-bindings", "hwdec",
                          "load-stats-overlay", "load-console", "load-osd-console",
                          "load-auto-profiles", "load-select", "load-positioning", "load-commands",
                          "load-context-menu"}) {
    setOption(mpv, off, "no");
  }
  setOption(mpv, "idle", "yes");
  mpv_request_log_messages(mpv, request_.verboseLog ? "v" : "no");
  QMutexLocker lock(&mutex_);
  waiting_ = mpv;
  return mpv;
}

void ClipWriter::destroy(mpv_handle* mpv) {
  {
    QMutexLocker lock(&mutex_);
    waiting_ = nullptr;
  }
  mpv_terminate_destroy(mpv);
}

bool ClipWriter::write() {
  bool sound = request_.audioTrack > 0;
  Outcome outcome = Outcome::Failed;
  do {
    mpv_handle* mpv = create();
    if (!mpv) return false;
    outcome = encode(mpv, sound);
    destroy(mpv);  // this is what completes the file
  } while (outcome == Outcome::NoSoundThere && std::exchange(sound, false));
  // mpv doesn't tell whether that worked, for example with a full disk.
  return outcome == Outcome::Encoded && !cancelled_ && isComplete() && !cancelled_;
}

ClipWriter::Outcome ClipWriter::encode(mpv_handle* mpv, bool sound) {
  setOption(mpv, "o", request_.target.toUtf8());
  setOption(mpv, "of", "mp4");
  setOption(mpv, "ofopts", "movflags=+faststart");  // plays while it is still downloading
  setOption(mpv, "ovc", "libx264");
  // Half of the processor stays free for the video that is playing.
  setOption(mpv, "ovcopts", "preset=veryfast,crf=20,threads=" +
                                QByteArray::number(std::max(1, QThread::idealThreadCount() / 2)));
  setOption(mpv, "oac", "aac");
  setOption(mpv, "oacopts", "b=192k");
  setOption(mpv, "audio-channels", "stereo");
  // What every device can decode. It needs even sizes. mpv converts the colours, not FFmpeg's scale:
  // that one turns RGB into the colours of old television, whatever the size.
  setOption(mpv, "vf", "format=fmt=yuv420p,lavfi=[scale=trunc(iw/2)*2:trunc(ih/2)*2]");
  setOption(mpv, "start", QByteArray::number(request_.start, 'f', 3));
  setOption(mpv, "end", QByteArray::number(request_.end, 'f', 3));
  setOption(mpv, "hr-seek", "yes");
  setOption(mpv, "osd-level", "0");
  const auto track = [](std::int64_t id) {
    return id > 0 ? QByteArray::number(qlonglong{id}) : QByteArray("no");
  };
  setOption(mpv, "aid", track(sound ? request_.audioTrack : 0));
  setOption(mpv, "sid", track(request_.subtitle.track));
  setOption(mpv, "secondary-sid", track(request_.secondSubtitle.track));
  // As MpvEngine shows them.
  setOption(mpv, "sub-codepage", "auto");
  setOption(mpv, "sub-ass-override", "scale");
  setOption(mpv, "sub-delay", QByteArray::number(request_.subtitleDelay, 'f', 3));
  setOption(mpv, "secondary-sub-delay", QByteArray::number(request_.subtitleDelay, 'f', 3));
  setOption(mpv, "sub-scale", QByteArray::number(request_.subtitleScale, 'f', 3));
  setOption(mpv, "sub-pos", QByteArray::number(request_.subtitlePosition));
  for (const auto& [name, value] : request_.subtitleLook) setOption(mpv, name, value);
  setOption(mpv, "video-rotate", QByteArray::number(request_.rotation));
  setOption(mpv, "deinterlace", request_.deinterlace ? "yes" : "no");
  if (!request_.fontsDir.isEmpty()) setOption(mpv, "sub-fonts-dir", request_.fontsDir);
  if (!request_.subtitleFont.isEmpty()) setOption(mpv, "sub-font", request_.subtitleFont);
  if (request_.selfContained) setOption(mpv, "access-references", "no");

  mpv_observe_property(mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
  if (mpv_initialize(mpv) < 0) return Outcome::Failed;
  // After the source is open and before the first picture.
  if (!request_.subtitle.file.isEmpty() || !request_.secondSubtitle.file.isEmpty()) {
    mpv_hook_add(mpv, 0, "on_preloaded", 0);
  }
  const char* load[] = {"loadfile", request_.source.constData(), nullptr};
  if (mpv_command(mpv, load) < 0) return Outcome::Failed;

  double reported = 0, stalled = 0;
  bool started = false;
  while (!cancelled_) {
    const mpv_event* event = mpv_wait_event(mpv, kStallSeconds);
    switch (event->event_id) {
      case MPV_EVENT_HOOK:
        // Only the video had to be self-contained: an .idx subtitle needs the .sub next to it.
        mpv_set_property_string(mpv, "access-references", "yes");
        if (!addSubtitles(mpv, request_.subtitle, "sid") ||
            !addSubtitles(mpv, request_.secondSubtitle, "secondary-sid")) {
          return Outcome::Failed;
        }
        mpv_hook_continue(mpv, static_cast<const mpv_event_hook*>(event->data)->id);
        break;
      case MPV_EVENT_PROPERTY_CHANGE: {
        const auto* p = static_cast<const mpv_event_property*>(event->data);
        if (p->format != MPV_FORMAT_DOUBLE) break;
        stalled = 0;
        const double done = *static_cast<const double*>(p->data) - request_.start;
        started = started || done > 0.5;
        const double share = std::clamp(done / (request_.end - request_.start), 0.0, 1.0);
        if (share < reported + 0.01) break;
        reported = share;
        emit progress(share);
        break;
      }
      case MPV_EVENT_LOG_MESSAGE: {
        const auto* msg = static_cast<const mpv_event_log_message*>(event->data);
        std::fprintf(stderr, "[clip/%s] %s: %s", msg->prefix, msg->level, msg->text);
        break;
      }
      case MPV_EVENT_END_FILE:
        return static_cast<const mpv_event_end_file*>(event->data)->reason ==
                       MPV_END_FILE_REASON_EOF
                   ? Outcome::Encoded
                   : Outcome::Failed;
      case MPV_EVENT_SHUTDOWN: return Outcome::Failed;
      case MPV_EVENT_NONE:
        // If the sound is over before the section starts, mpv waits for it for good.
        if (sound && !started && number(mpv, "video-params/w") > 0 &&
            number(mpv, "audio-params/samplerate") == 0) {
          return Outcome::NoSoundThere;
        }
        stalled += kStallSeconds;
        if (stalled >= kGiveUpSeconds) return Outcome::Failed;
        break;
      default: break;
    }
  }
  return Outcome::Failed;
}

bool ClipWriter::addSubtitles(mpv_handle* mpv, const Subtitle& subtitle,
                              const char* selection) const {
  if (subtitle.file.isEmpty()) return true;
  const std::int64_t before = number(mpv, "track-list/count");
  const char* add[] = {"sub-add", subtitle.file.constData(), "auto", nullptr};
  if (mpv_command(mpv, add) < 0) return false;  // gone since the player read it
  const std::int64_t count = number(mpv, "track-list/count");
  for (std::int64_t i = before; i < count; ++i) {
    const QByteArray track = "track-list/" + QByteArray::number(qlonglong{i});
    int external = 0;
    mpv_get_property(mpv, (track + "/external").constData(), MPV_FORMAT_FLAG, &external);
    if (!external || number(mpv, track + "/ff-index") != subtitle.stream) continue;
    const QByteArray id = QByteArray::number(qlonglong{number(mpv, track + "/id")});
    return mpv_set_property_string(mpv, selection, id.constData()) >= 0;
  }
  return false;
}

// Whether the clip can be played, and doesn't stop early because its source did.
bool ClipWriter::isComplete() {
  mpv_handle* mpv = create();
  if (!mpv) return false;
  setOption(mpv, "vo", "null");
  setOption(mpv, "ao", "null");
  setOption(mpv, "pause", "yes");
  const QByteArray path = request_.target.toUtf8();
  const char* load[] = {"loadfile", path.constData(), nullptr};
  bool complete = false;
  if (mpv_initialize(mpv) >= 0 && mpv_command(mpv, load) >= 0) {
    for (bool waiting = true; waiting && !cancelled_;) {
      switch (mpv_wait_event(mpv, -1)->event_id) {
        case MPV_EVENT_FILE_LOADED: {
          double duration = 0;
          mpv_get_property(mpv, "duration", MPV_FORMAT_DOUBLE, &duration);
          const double wanted = request_.end - request_.start;
          complete = duration > 0 && duration >= wanted - std::max(2.0, wanted / 10) &&
                     number(mpv, "current-tracks/video/id") > 0;
          waiting = false;
          break;
        }
        case MPV_EVENT_END_FILE:
        case MPV_EVENT_SHUTDOWN: waiting = false; break;
        default: break;
      }
    }
  }
  destroy(mpv);
  return complete;
}

}  // namespace chobi
