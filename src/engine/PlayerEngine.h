// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

#include "core/AudioDevice.h"
#include "core/IPlayerEngine.h"

namespace chobi {

// Qt-facing engine abstraction: the command interface from core plus change notifications.
// The UI depends only on this class; MpvEngine is one implementation, tests use a fake.
class PlayerEngine : public QObject, public core::IPlayerEngine {
  Q_OBJECT

 public:
  using QObject::QObject;

  // How far down the picture text subtitles may reach, in percent of its height. The window
  // lifts them above the controls while those are shown.
  virtual void setSubtitleFloor(int percent) { (void)percent; }
  // The same for the second subtitle at the top, and what covers it there: where it may begin.
  virtual void setSubtitleCeiling(int percent) { (void)percent; }

  // Width / height of the whole picture as shown, without black bars; 0: nothing shown yet.
  virtual double videoAspect() const { return 0; }

  // Asks the system where sound can go. Answered with audioDevicesListed().
  virtual void requestAudioDevices() {}

  // A small picture of the open video at about this time, at most `box` pixels large. Answered with
  // thumbnailReady(), but only the last request counts. Costs nothing until the first one.
  virtual void requestThumbnail(double seconds, const QSize& box) {
    (void)seconds;
    (void)box;
  }

 signals:
  void fileStarted();
  void fileLoaded();
  void fileEnded();  // closed for any reason: stopped, failed or replaced by the next file
  void fileFailed(const QString& message);
  void playbackRestarted();  // first frame after a load or seek is ready
  void positionChanged(double seconds);
  void durationChanged(double seconds);
  void pausedChanged(bool paused);
  void volumeChanged(double volume);
  void mutedChanged(bool muted);
  void speedChanged(double speed);
  void subtitlesVisibleChanged(bool visible);
  void subtitleDelayChanged(double seconds);
  void subtitleScaleChanged(double scale);
  void subtitleLookChanged();
  void subtitleLineChanged();              // another line is on show
  void subtitleLineMissing(bool forward);  // answers seekSubtitleLine(): there is none that way
  void audioDelayChanged(double seconds);
  void eofReachedChanged(bool eof);
  void bufferingChanged(bool buffering);
  void tracksChanged();
  void chaptersChanged();
  void loopChanged(double start, double end);
  void fillScreenChanged(bool fill);
  void aspectRatioChanged(double ratio);
  void zoomChanged(double zoom);
  void rotationChanged(int degrees);
  void brightnessChanged(int level);
  void contrastChanged(int level);
  void deinterlaceChanged(bool on);
  void audioDeviceChanged();
  // `system` is the one in use, see core::devicesToOffer().
  void audioDevicesListed(const std::vector<core::AudioDevice>& all, const std::string& system);
  void volumeBoostChanged(double decibels);
  void nightModeChanged(bool on);
  void videoAspectChanged();
  void thumbnailReady(double seconds, const QImage& picture);  // null: none to be had
  void screenshotFinished(const QString& path, bool saved);
  void clipProgress(double share);  // 0..1
  void clipFinished(const QString& path, bool saved);  // not saved: no file is left there
  void mediaTitleChanged(const QString& title);
  void hwdecChanged(const QString& hwdec);
  void warningRaised(const QString& message);
};

}  // namespace chobi
