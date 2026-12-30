// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/Thumbnailer.h"

#include <mpv/client.h>

#include <cstring>
#include <utility>

#include <QDeadlineTimer>
#include <QMutexLocker>

namespace chobi {
namespace {

constexpr int kIdleMs = 20000;     // keeps the file open and some memory for this long
constexpr int kPatienceMs = 5000;  // a slow drive gets this long for one picture

QByteArray filterFor(const QSize& box) {
  // Small before anything else happens to it: a 4K picture has 33 MB.
  const QByteArray w = QByteArray::number(box.width()), h = QByteArray::number(box.height());
  return "lavfi=[scale=w='max(2,trunc(min(" + w + "," + h + "*dar)/2)*2)':h='max(2,trunc(min(" + h +
         "," + w + "/dar)/2)*2)':flags=fast_bilinear,setsar=1]";
}

QImage toImage(const mpv_node& node) {
  if (node.format != MPV_FORMAT_NODE_MAP) return {};
  std::int64_t width = 0, height = 0, stride = 0;
  const mpv_byte_array* data = nullptr;
  bool known = false;
  for (int i = 0; i < node.u.list->num; ++i) {
    const char* key = node.u.list->keys[i];
    const mpv_node& v = node.u.list->values[i];
    if (v.format == MPV_FORMAT_INT64) {
      if (std::strcmp(key, "w") == 0) width = v.u.int64;
      if (std::strcmp(key, "h") == 0) height = v.u.int64;
      if (std::strcmp(key, "stride") == 0) stride = v.u.int64;
    } else if (v.format == MPV_FORMAT_BYTE_ARRAY && std::strcmp(key, "data") == 0) {
      data = v.u.ba;
    } else if (v.format == MPV_FORMAT_STRING && std::strcmp(key, "format") == 0) {
      known = std::strcmp(v.u.string, "bgr0") == 0;
    }
  }
  if (!known || !data || width <= 0 || height <= 0 || width > 8192 || height > 8192 ||
      stride < width * 4 || data->size < static_cast<std::size_t>(stride * height)) {
    return {};
  }
  return QImage(static_cast<const uchar*>(data->data), static_cast<int>(width),
                static_cast<int>(height), static_cast<qsizetype>(stride), QImage::Format_RGB32)
      .copy();
}

}  // namespace

Thumbnailer::Thumbnailer(QByteArray file, int rotation, QObject* parent)
    : QThread(parent), file_(std::move(file)), rotation_(rotation) {}

Thumbnailer::~Thumbnailer() {
  cancel();
  wait();
}

bool Thumbnailer::request(double seconds, const QSize& box) {
  QMutexLocker lock(&mutex_);
  if (ended_ || cancelled_) return false;
  order_ = Order{seconds, box};
  ordered_.wakeOne();
  return true;
}

void Thumbnailer::cancel() {
  QMutexLocker lock(&mutex_);
  cancelled_ = true;
  ordered_.wakeOne();
  if (mpv_) mpv_wakeup(mpv_);
}

bool Thumbnailer::cancelled() {
  QMutexLocker lock(&mutex_);
  return cancelled_;
}

std::optional<Thumbnailer::Order> Thumbnailer::nextOrder() {
  QMutexLocker lock(&mutex_);
  const QDeadlineTimer idle(kIdleMs);
  while (!order_ && !cancelled_ && ordered_.wait(&mutex_, idle)) {
  }
  if (order_ && !cancelled_) return std::exchange(order_, std::nullopt);
  ended_ = true;
  return std::nullopt;
}

void Thumbnailer::run() {
  while (const std::optional<Order> order = nextOrder()) {
    const QImage image = mpv_ || open(*order) ? picture(*order) : QImage();
    if (cancelled()) break;
    emit ready(order->seconds, image);
    if (image.isNull()) break;
  }
  mpv_handle* mpv = nullptr;
  {
    QMutexLocker lock(&mutex_);
    ended_ = true;
    mpv = std::exchange(mpv_, nullptr);
  }
  if (mpv) mpv_terminate_destroy(mpv);
}

// Starts with the first picture, so that the beginning of the film isn't decoded for nothing.
bool Thumbnailer::open(const Order& first) {
  mpv_handle* mpv = mpv_create();
  if (!mpv) return false;
  {
    QMutexLocker lock(&mutex_);
    mpv_ = mpv;
  }
  const auto set = [mpv](const char* name, const QByteArray& value) {
    mpv_set_option_string(mpv, name, value.constData());
  };
  for (const char* off :
       {"config", "load-scripts", "osc", "ytdl", "terminal", "sub-auto", "audio-file-auto",
        "cover-art-auto", "input-default-bindings", "hwdec", "load-stats-overlay", "load-console",
        "load-osd-console", "load-auto-profiles", "load-select", "load-positioning",
        "load-commands", "load-context-menu", "aid", "sid", "hr-seek", "cache",
        // As for the video that plays: the file may not make mpv open others.
        "access-references"}) {
    set(off, "no");
  }
  set("vo", "null");
  set("ao", "null");
  set("pause", "yes");
  set("keep-open", "always");
  set("osd-level", "0");
  set("demuxer-readahead-secs", "0");
  set("demuxer-max-bytes", "4MiB");
  set("demuxer-max-back-bytes", "0");
  // Nobody sees at this size what is left out, and the video that plays needs the processor more.
  set("vd-lavc-threads", "2");
  set("vd-lavc-fast", "yes");
  set("vd-lavc-skiploopfilter", "all");
  set("vf", filterFor(first.box));
  set("video-rotate", QByteArray::number(rotation_));
  set("start", QByteArray::number(first.seconds, 'f', 3));
  box_ = first.box;
  mpv_request_log_messages(mpv, "no");
  if (mpv_initialize(mpv) < 0) return false;
  const char* load[] = {"loadfile", file_.constData(), nullptr};
  return mpv_command(mpv, load) >= 0 && waitForPicture();
}

bool Thumbnailer::waitForPicture() {
  const QDeadlineTimer patience(kPatienceMs);
  while (!cancelled() && !patience.hasExpired()) {
    const double left = static_cast<double>(patience.remainingTime()) / 1000;
    switch (mpv_wait_event(mpv_, left)->event_id) {
      case MPV_EVENT_PLAYBACK_RESTART: return true;
      case MPV_EVENT_END_FILE:
      case MPV_EVENT_SHUTDOWN: return false;
      default: break;
    }
  }
  return false;
}

QImage Thumbnailer::picture(const Order& order) {
  if (order.box != box_) {  // moved to a screen with other pixels
    box_ = order.box;
    mpv_set_property_string(mpv_, "vf", filterFor(box_).constData());
  }
  const QByteArray time = QByteArray::number(order.seconds, 'f', 3);
  const char* seek[] = {"seek", time.constData(), "absolute+keyframes", nullptr};
  if (!atFirst_ && (mpv_command(mpv_, seek) < 0 || !waitForPicture())) return {};
  atFirst_ = false;
  const char* shot[] = {"screenshot-raw", "video", nullptr};
  mpv_node node;
  if (mpv_command_ret(mpv_, shot, &node) < 0) return {};
  QImage image = toImage(node);
  mpv_free_node_contents(&node);
  // mpv turns a video that was filmed upright only after the filter.
  if (image.width() > box_.width() || image.height() > box_.height()) {
    image = image.scaled(box_, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  }
  return image;
}

}  // namespace chobi
