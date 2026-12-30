// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <utility>
#include <vector>

#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QThread>

struct mpv_handle;

namespace chobi {

// Writes a part of a video as an MP4 file (H.264 and AAC, which phones, browsers and messengers all
// play), on a thread of its own. A second mpv does it, unseen and without touching the one that
// plays. It encodes the pictures again instead of copying them: a copy can only start at a keyframe,
// often seconds too early. Subtitles become part of the picture.
class ClipWriter final : public QThread {
  Q_OBJECT

 public:
  struct Subtitle {
    std::int64_t track = 0;  // one in the source; 0: none
    QByteArray file;         // instead of that: one from this file,
    int stream = 0;          // see core::Track::streamIndex
  };
  struct Request {
    QByteArray source;  // path or URL
    bool selfContained = true;  // the source may not make mpv open other files
    QString target;     // overwritten
    double start = 0, end = 0;  // seconds
    std::int64_t audioTrack = 0;     // 0: no sound
    Subtitle subtitle, secondSubtitle;  // the second one at the top
    double subtitleDelay = 0;
    double subtitleScale = 1;
    std::vector<std::pair<const char*, QByteArray>> subtitleLook;  // mpv's options
    int subtitlePosition = 100;
    int rotation = 0;
    bool deinterlace = false;
    QByteArray fontsDir, subtitleFont;  // as in MpvEngine::Options
    bool verboseLog = false;
  };

  explicit ClipWriter(Request request, QObject* parent = nullptr);
  ~ClipWriter() override;  // cancels, and waits until that is done

  void cancel();
  const QString& target() const { return request_.target; }
  // Once finished() is out. If not, the target is gone.
  bool saved() const { return saved_; }

 signals:
  void progress(double share);  // 0..1

 protected:
  void run() override;

 private:
  bool write();
  enum class Outcome { Encoded, Failed, NoSoundThere };
  Outcome encode(mpv_handle* mpv, bool sound);
  bool isComplete();
  bool addSubtitles(mpv_handle* mpv, const Subtitle& subtitle, const char* selection) const;
  mpv_handle* create();
  void destroy(mpv_handle* mpv);

  const Request request_;
  std::atomic<bool> cancelled_{false};
  bool saved_ = false;
  QMutex mutex_;                  // for the next one
  mpv_handle* waiting_ = nullptr;  // to be woken up by cancel()
};

}  // namespace chobi
