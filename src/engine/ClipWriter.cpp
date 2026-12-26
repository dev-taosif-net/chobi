// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/ClipWriter.h"

#include <mpv/client.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

#include <QFile>
#include <QMutexLocker>

namespace chobi {
namespace {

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
  mpv_handle* mpv = create();
  if (!mpv) return false;
  const bool encoded = encode(mpv);
  destroy(mpv);  // this is what completes the file
  // mpv doesn't tell whether that worked, for example with a full disk.
  return encoded && !cancelled_ && isPlayable() && !cancelled_;
}

bool ClipWriter::encode(mpv_handle* mpv) {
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
  // What every device can decode. It needs even sizes.
  setOption(mpv, "vf", "lavfi=[scale=trunc(iw/2)*2:trunc(ih/2)*2,format=yuv420p]");
  setOption(mpv, "start", QByteArray::number(request_.start, 'f', 3));
  setOption(mpv, "end", QByteArray::number(request_.end, 'f', 3));
  setOption(mpv, "hr-seek", "yes");
  setOption(mpv, "osd-level", "0");
  const auto track = [](std::int64_t id) {
    return id > 0 ? QByteArray::number(qlonglong{id}) : QByteArray("no");
  };
  setOption(mpv, "aid", track(request_.audioTrack));
  setOption(mpv, "sid", track(request_.subtitleTrack));
  // As MpvEngine shows them.
  setOption(mpv, "sub-codepage", "auto");
  setOption(mpv, "sub-ass-override", "scale");
  setOption(mpv, "sub-delay", QByteArray::number(request_.subtitleDelay, 'f', 3));
  setOption(mpv, "sub-scale", QByteArray::number(request_.subtitleScale, 'f', 3));
  if (!request_.fontsDir.isEmpty()) setOption(mpv, "sub-fonts-dir", request_.fontsDir);
  if (!request_.subtitleFont.isEmpty()) setOption(mpv, "sub-font", request_.subtitleFont);
  if (request_.selfContained) setOption(mpv, "access-references", "no");

  mpv_observe_property(mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
  if (mpv_initialize(mpv) < 0) return false;
  // After the source is open and before the first picture.
  if (!request_.subtitleFile.isEmpty()) mpv_hook_add(mpv, 0, "on_preloaded", 0);
  const char* load[] = {"loadfile", request_.source.constData(), nullptr};
  if (mpv_command(mpv, load) < 0) return false;

  double reported = 0;
  while (!cancelled_) {
    const mpv_event* event = mpv_wait_event(mpv, -1);
    switch (event->event_id) {
      case MPV_EVENT_HOOK:
        addSubtitles(mpv);
        mpv_hook_continue(mpv, static_cast<const mpv_event_hook*>(event->data)->id);
        break;
      case MPV_EVENT_PROPERTY_CHANGE: {
        const auto* p = static_cast<const mpv_event_property*>(event->data);
        if (p->format != MPV_FORMAT_DOUBLE) break;
        const double share = std::clamp((*static_cast<const double*>(p->data) - request_.start) /
                                            (request_.end - request_.start), 0.0, 1.0);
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
               MPV_END_FILE_REASON_EOF;
      case MPV_EVENT_SHUTDOWN: return false;
      default: break;
    }
  }
  return false;
}

void ClipWriter::addSubtitles(mpv_handle* mpv) const {
  // Only the video had to be self-contained: an .idx subtitle needs the .sub next to it.
  mpv_set_property_string(mpv, "access-references", "yes");
  // Tracks are numbered in the order they come, those of the source first.
  std::int64_t last = 0;
  const std::int64_t count = number(mpv, "track-list/count");
  for (std::int64_t i = 0; i < count; ++i) {
    const QByteArray track = "track-list/" + QByteArray::number(qlonglong{i});
    char* type = mpv_get_property_string(mpv, (track + "/type").constData());
    if (type && std::strcmp(type, "sub") == 0) last = std::max(last, number(mpv, track + "/id"));
    mpv_free(type);
  }
  const char* add[] = {"sub-add", request_.subtitleFile.constData(), "auto", nullptr};
  if (mpv_command(mpv, add) < 0) return;
  mpv_set_property_string(
      mpv, "sid", QByteArray::number(qlonglong{last + 1 + request_.subtitleIndex}).constData());
}

bool ClipWriter::isPlayable() {
  mpv_handle* mpv = create();
  if (!mpv) return false;
  setOption(mpv, "vo", "null");
  setOption(mpv, "ao", "null");
  setOption(mpv, "pause", "yes");
  const QByteArray path = request_.target.toUtf8();
  const char* load[] = {"loadfile", path.constData(), nullptr};
  bool playable = false;
  if (mpv_initialize(mpv) >= 0 && mpv_command(mpv, load) >= 0) {
    for (bool waiting = true; waiting && !cancelled_;) {
      switch (mpv_wait_event(mpv, -1)->event_id) {
        case MPV_EVENT_FILE_LOADED: {
          double duration = 0;
          mpv_get_property(mpv, "duration", MPV_FORMAT_DOUBLE, &duration);
          playable = duration > 0 && number(mpv, "current-tracks/video/id") > 0;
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
  return playable;
}

}  // namespace chobi
