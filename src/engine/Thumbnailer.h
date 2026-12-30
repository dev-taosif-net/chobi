// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include <QByteArray>
#include <QImage>
#include <QMutex>
#include <QSize>
#include <QThread>
#include <QWaitCondition>

struct mpv_handle;

namespace chobi {

// Small pictures of places in a video, for the preview over the seek bar, made on a thread of its
// own by a second mpv that is neither seen nor heard. Each is the keyframe before the place: that
// is the only picture that can be had at once. Ends by itself when nothing was asked for a while.
class Thumbnailer final : public QThread {
  Q_OBJECT

 public:
  // `rotation`: how the user turned the video, in degrees.
  Thumbnailer(QByteArray file, int rotation, QObject* parent = nullptr);
  ~Thumbnailer() override;  // cancels, and waits until that is done

  // Only the last one counts if they come faster than pictures do. False: it has ended.
  bool request(double seconds, const QSize& box);
  void cancel();  // doesn't wait

 signals:
  void ready(double seconds, const QImage& picture);  // null: none to be had, now or later

 protected:
  void run() override;

 private:
  struct Order {
    double seconds;
    QSize box;
  };
  std::optional<Order> nextOrder();
  bool open(const Order& first);
  QImage picture(const Order& order);
  bool waitForPicture();
  bool cancelled();

  const QByteArray file_;
  const int rotation_;
  mpv_handle* mpv_ = nullptr;  // used by its thread; cancel() only wakes it up
  QSize box_;                  // what it makes pictures for now
  bool atFirst_ = true;        // open() went to the first one already

  QMutex mutex_;  // for the rest, and for mpv_ to come and go
  QWaitCondition ordered_;
  std::optional<Order> order_;
  bool cancelled_ = false;
  bool ended_ = false;
};

}  // namespace chobi
