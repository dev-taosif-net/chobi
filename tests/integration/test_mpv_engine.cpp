// SPDX-License-Identifier: GPL-3.0-or-later
// Real libmpv (vo=null, ao=null) against the generated fixture corpus: format coverage,
// audio-track switching, exact seeking, external subtitles, broken files, rapid switching.
#include <QtTest>

#include <mpv/client.h>

#include <algorithm>
#include <array>
#include <clocale>
#include <cmath>
#include <memory>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTransform>
#include <QtEndian>

#include "core/Awake.h"
#include "engine/MpvEngine.h"
#include "engine/PipeWire.h"

using chobi::MpvEngine;
using chobi::PlayerEngine;
using chobi::core::Awake;
using chobi::core::SubtitleFile;
using chobi::core::Track;
using chobi::core::TrackType;

namespace {

QString fixture(const QString& name) { return QDir(QStringLiteral(CHOBI_FIXTURE_DIR)).filePath(name); }

const QString kUnicodeBase = QString::fromUtf8(u8"ছবি টেস্ট ✓ Movie");

std::vector<const Track*> tracksOf(const std::vector<Track>& all, TrackType type) {
  std::vector<const Track*> out;
  for (const Track& t : all) {
    if (t.type == type) out.push_back(&t);
  }
  return out;
}

const Track* selectedOf(const std::vector<Track>& all, TrackType type) {
  for (const Track* t : tracksOf(all, type)) {
    if (t->selected) return t;
  }
  return nullptr;
}

#define REQUIRE_FIXTURE(name)                                                   \
  do {                                                                          \
    if (!QFile::exists(fixture(name))) QSKIP(qPrintable("fixture missing: " + QString(name))); \
  } while (0)

}  // namespace

class MpvEngineTest : public QObject {
  Q_OBJECT

  std::unique_ptr<MpvEngine> engine;

  // Opens and waits for file-loaded (true) or file-failed (false).
  bool load(const QString& path, double start = 0, std::vector<SubtitleFile> subs = {},
            QString* error = nullptr) {
    QSignalSpy loaded(engine.get(), &PlayerEngine::fileLoaded);
    QSignalSpy failed(engine.get(), &PlayerEngine::fileFailed);
    engine->open(path.toStdString(), start, std::move(subs));
    QElapsedTimer t;
    t.start();
    while (loaded.isEmpty() && failed.isEmpty() && t.elapsed() < 15000) QTest::qWait(5);
    if (!failed.isEmpty() && error) *error = failed.first().first().toString();
    return !loaded.isEmpty();
  }

  // Opens a file and returns the audio track mpv settled on; 0: no sound, -1: didn't open.
  std::int64_t audioAfterOpening(const QString& name) {
    if (!load(fixture(name))) return -1;
    return settledAudio();
  }
  std::int64_t settledAudio() {
    QTest::qWait(300);
    const Track* t = selectedOf(engine->tracks(), TrackType::Audio);
    return t ? t->id : 0;
  }

  // What mpv itself has, not the engine's copy.
  double mpvValue(const char* name) const {
    double v = -1;
    mpv_get_property(engine->handle(), name, MPV_FORMAT_DOUBLE, &v);
    return v;
  }

  // The current frame at the video's own size, with or without its subtitles.
  QImage picture(bool subtitles) const {
    int visible = subtitles ? 1 : 0;
    mpv_set_property(engine->handle(), "sub-visibility", MPV_FORMAT_FLAG, &visible);
    QTemporaryDir dir;
    const QByteArray file = dir.filePath(QStringLiteral("shot.png")).toUtf8();
    const char* args[] = {"screenshot-to-file", file.constData(), "subtitles", nullptr};
    if (mpv_command(engine->handle(), args) < 0) return {};
    return QImage(QString::fromUtf8(file)).convertToFormat(QImage::Format_RGB32);
  }

  // A second of sound as it would reach the speakers, over all channels, in dB of full scale.
  struct Level {
    double rms = -200, peak = -200;
  };

  // Plays the file into a WAV file, as fast as it goes, and measures it second by second.
  std::vector<Level> levels(const QString& path) {
    QTemporaryDir dir;
    const QByteArray wav = dir.filePath(QStringLiteral("out.wav")).toUtf8();
    mpv_set_property_string(engine->handle(), "vid", "no");  // or it would play at normal speed
    mpv_set_property_string(engine->handle(), "ao", "pcm");
    mpv_set_property_string(engine->handle(), "ao-pcm-file", wav.constData());
    std::vector<Level> out;
    if (!load(path)) return out;
    if (!QTest::qWaitFor([&] { return engine->state().eofReached; }, 30000)) return out;
    QSignalSpy ended(engine.get(), &PlayerEngine::fileEnded);
    engine->stop();
    if (ended.isEmpty() && !ended.wait(5000)) return out;
    mpv_set_property_string(engine->handle(), "ao", "null");  // closes the file

    QFile f(QString::fromUtf8(wav));
    if (!f.open(QIODevice::ReadOnly)) return out;
    const QByteArray bytes = f.readAll();
    const qsizetype format = bytes.indexOf("fmt ") + 8, data = bytes.indexOf("data") + 8;
    if (format < 8 || data < 8) return out;
    const auto u16 = [&](qsizetype at) { return qFromLittleEndian<quint16>(bytes.constData() + at); };
    const int channels = u16(format + 2), bits = u16(format + 14);
    const auto rate = qFromLittleEndian<quint32>(bytes.constData() + format + 4);
    const auto sample = [&](qsizetype i) -> double {
      const char* p = bytes.constData() + data + i * bits / 8;
      return bits == 16 ? qFromLittleEndian<qint16>(p) / 32768.0
                        : static_cast<double>(qFromLittleEndian<float>(p));
    };
    if (bits != 16 && bits != 32) return out;
    const qsizetype second = static_cast<qsizetype>(rate) * channels;
    const qsizetype count = (bytes.size() - data) / (bits / 8);
    for (qsizetype start = 0; start + second <= count; start += second) {
      double sum = 0, peak = 0;
      for (qsizetype i = start; i < start + second; ++i) {
        const double v = sample(i);
        sum += v * v;
        peak = std::max(peak, std::fabs(v));
      }
      out.push_back({10 * std::log10(sum / static_cast<double>(second) + 1e-20),
                     20 * std::log10(peak + 1e-10)});
    }
    return out;
  }

  QByteArray mpvText(const char* name) const {
    char* value = mpv_get_property_string(engine->handle(), name);
    const QByteArray out(value);
    mpv_free(value);
    return out;
  }

 private slots:
  void initTestCase() {
    std::setlocale(LC_NUMERIC, "C");
    chobi::avoidMissingPipeWire();  // as in main()
  }

  void init() {
    MpvEngine::Options o;
    o.headless = true;
    o.preferredLanguages = {QStringLiteral("bn"), QStringLiteral("en")};
    o.verboseLog = qEnvironmentVariableIntValue("CHOBI_MPV_LOG") == 1;
    engine = std::make_unique<MpvEngine>(o);
    QVERIFY2(engine->isValid(), qPrintable(engine->initError()));
  }

  void cleanup() { engine.reset(); }

  void playsH264AndReportsDuration() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTRY_VERIFY_WITH_TIMEOUT(std::fabs(engine->state().duration - 12.0) < 0.2, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0.5, 5000);  // actually playing
    QVERIFY(!engine->state().paused);
  }

  void formatCoverage_data() {
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("codec");
    QTest::newRow("H.264/MP4") << "h264_aac.mp4" << "h264";
    QTest::newRow("HEVC/MKV") << "hevc.mkv" << "hevc";
    QTest::newRow("HEVC 10-bit") << "hevc10.mkv" << "hevc";
    QTest::newRow("VP9/WebM") << "vp9.webm" << "vp9";
    QTest::newRow("AV1/MKV") << "av1.mkv" << "av1";
    QTest::newRow("MPEG-2/TS") << "mpeg2.ts" << "mpeg2video";
    QTest::newRow("MPEG-2/VOB") << "mpeg2.vob" << "mpeg2video";
    QTest::newRow("MPEG-4/AVI") << "mpeg4.avi" << "mpeg4";
    QTest::newRow("WMV2/ASF") << "wmv2.wmv" << "wmv2";
    QTest::newRow("FLV1/FLV") << "flv1.flv" << "flv1";
    QTest::newRow("Theora/OGV") << "theora.ogv" << "theora";
    QTest::newRow("ProRes/MOV") << "prores.mov" << "prores";
    QTest::newRow("H.263/3GP") << "h263.3gp" << "h263";
    QTest::newRow("MJPEG/AVI") << "mjpeg.avi" << "mjpeg";
    QTest::newRow("FFV1/NUT") << "ffv1.nut" << "ffv1";
    QTest::newRow("DNxHD/MXF") << "dnxhd.mxf" << "dnxhd";
  }

  void formatCoverage() {
    QFETCH(QString, file);
    QFETCH(QString, codec);
    REQUIRE_FIXTURE(file);
    QString error;
    QVERIFY2(load(fixture(file), 0, {}, &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(selectedOf(engine->tracks(), TrackType::Video) != nullptr, 5000);
    QCOMPARE(QString::fromStdString(selectedOf(engine->tracks(), TrackType::Video)->codec), codec);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0.2, 8000);  // decodes, not just demuxes
  }

  void listsMultipleAudioTracksWithMetadata() {
    REQUIRE_FIXTURE("multi_audio.mkv");
    QVERIFY(load(fixture("multi_audio.mkv")));
    QTRY_COMPARE_WITH_TIMEOUT(tracksOf(engine->tracks(), TrackType::Audio).size(), std::size_t{3},
                              5000);
    const auto audio = tracksOf(engine->tracks(), TrackType::Audio);
    QCOMPARE(audio[0]->language, std::string("eng"));
    QCOMPARE(audio[0]->codec, std::string("aac"));
    QCOMPARE(audio[0]->channels, 2);
    QCOMPARE(audio[1]->language, std::string("ben"));
    QCOMPARE(audio[1]->codec, std::string("ac3"));
    QCOMPARE(audio[1]->channels, 6);
    QCOMPARE(audio[1]->title, std::string("Bangla dub"));
    QCOMPARE(audio[2]->codec, std::string("opus"));
    QCOMPARE(audio[2]->channels, 1);
    QVERIFY(audio[2]->language.empty() || audio[2]->language == "und");
  }

  void switchesAudioTrackWithoutRestarting() {
    REQUIRE_FIXTURE("multi_audio.mkv");
    QVERIFY(load(fixture("multi_audio.mkv")));
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 1.0, 8000);
    QSignalSpy restarted(engine.get(), &PlayerEngine::fileStarted);
    const double before = engine->state().position;
    const auto audio = tracksOf(engine->tracks(), TrackType::Audio);
    const std::int64_t target = audio[1]->id;

    QElapsedTimer timer;
    timer.start();
    engine->selectAudioTrack(target);
    // Wait for mpv's own track-list (not our optimistic copy) to confirm.
    QTRY_VERIFY_WITH_TIMEOUT(
        [&] {
          const Track* sel = selectedOf(engine->tracks(), TrackType::Audio);
          return sel && sel->id == target && engine->state().position > before + 0.2;
        }(),
        5000);
    qInfo("audio switch confirmed after %lld ms", static_cast<long long>(timer.elapsed()));
    QVERIFY(restarted.isEmpty());                    // same file, no reload
    QVERIFY(engine->state().position >= before);     // position kept
  }

  void startsInTheRememberedLanguage_data() {
    QTest::addColumn<QString>("language");
    QTest::addColumn<QString>("file");
    QTest::addColumn<int>("track");
    QTest::newRow("bn finds ben") << "bn" << "multi_audio.mkv" << 2;
    QTest::newRow("hi finds hi-IN") << "hi" << "dub_region.mkv" << 2;
    QTest::newRow("hi-IN finds hin") << "hi-IN" << "dubs.mkv" << 3;
    QTest::newRow("first of several, not the commentary") << "hi" << "dubs.mkv" << 3;
    QTest::newRow("only a commentary: default") << "hi" << "commentary_only.mkv" << 1;
    QTest::newRow("language missing: default") << "hi" << "multi_audio.mkv" << 1;
    QTest::newRow("nothing remembered: default") << "" << "dubs.mkv" << 1;
  }

  void startsInTheRememberedLanguage() {
    QFETCH(QString, language);
    QFETCH(QString, file);
    QFETCH(int, track);
    REQUIRE_FIXTURE(file);
    REQUIRE_FIXTURE("h264_aac.mp4");
    if (!language.isEmpty()) engine->setAudioLanguage(language.toStdString());
    QCOMPARE(audioAfterOpening(file), std::int64_t{track});
    QCOMPARE(audioAfterOpening("h264_aac.mp4"), std::int64_t{1});
    QCOMPARE(audioAfterOpening(file), std::int64_t{track});
  }

  // mpv applies a picked track number to the next file when the track layout is the same.
  void pickedTrackCarriesOverOnlyWhenItShould() {
    REQUIRE_FIXTURE("multi_audio.mkv");
    REQUIRE_FIXTURE("dubs.mkv");
    // Nothing remembered, untagged track: the next episode keeps it.
    QCOMPARE(audioAfterOpening("multi_audio.mkv"), std::int64_t{1});
    engine->selectAudioTrack(3);
    QCOMPARE(settledAudio(), std::int64_t{3});
    QCOMPARE(audioAfterOpening("multi_audio.mkv"), std::int64_t{3});

    // A remembered language wins over the untagged track picked last.
    engine->setAudioLanguage("bn");
    engine->selectAudioTrack(1);
    engine->selectAudioTrack(3);
    QCOMPARE(settledAudio(), std::int64_t{3});
    QCOMPARE(audioAfterOpening("multi_audio.mkv"), std::int64_t{2});

    // Surround in the remembered language is kept, a commentary never is.
    engine->setAudioLanguage("hi");
    QCOMPARE(audioAfterOpening("dubs.mkv"), std::int64_t{3});
    engine->selectAudioTrack(4);
    QCOMPARE(settledAudio(), std::int64_t{4});
    QCOMPARE(audioAfterOpening("dubs.mkv"), std::int64_t{4});
    engine->selectAudioTrack(2);
    QCOMPARE(settledAudio(), std::int64_t{2});  // still the user's choice for this file
    QCOMPARE(audioAfterOpening("dubs.mkv"), std::int64_t{3});
  }

  void fileSwitchNeverLeavesAudioOff() {
    REQUIRE_FIXTURE("multi_audio.mkv");
    REQUIRE_FIXTURE("h264_aac.mp4");
    engine->setAudioLanguage("bn");
    QCOMPARE(audioAfterOpening("multi_audio.mkv"), std::int64_t{2});
    engine->selectAudioTrack(2);  // the track that is already playing
    QCOMPARE(audioAfterOpening("h264_aac.mp4"), std::int64_t{1});

    QCOMPARE(audioAfterOpening("multi_audio.mkv"), std::int64_t{2});
    engine->open(fixture("h264_aac.mp4").toStdString(), 0, {});
    engine->selectAudioTrack(3);  // the old file's track, picked while the next one opens
    QTRY_COMPARE_WITH_TIMEOUT(tracksOf(engine->tracks(), TrackType::Audio).size(), std::size_t{1},
                              5000);
    QCOMPARE(settledAudio(), std::int64_t{1});
  }

  void exactSeekLandsOnTarget() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4")));
    engine->setPaused(true);
    for (double target : {5.0, 7.37, 2.0}) {
      QSignalSpy restarted(engine.get(), &PlayerEngine::playbackRestarted);
      QElapsedTimer timer;
      timer.start();
      engine->seekAbsolute(target, true);
      QVERIFY(restarted.wait(5000));
      qInfo("seek to %.2f: frame ready after %lld ms", target,
            static_cast<long long>(timer.elapsed()));
      QTRY_VERIFY_WITH_TIMEOUT(std::fabs(engine->state().position - target) < 0.05, 2000);
    }
  }

  void relativeSeekIsAKeyframeSeekInTheSeekDirection() {
    // Keyframes at 0, 10 and 20 s only. An exact seek would decode up to its target; the
    // arrow-key seek must land on a keyframe instead, and never against the key's direction.
    REQUIRE_FIXTURE("long_gop.mp4");
    QVERIFY(load(fixture("long_gop.mp4"), 12.0));
    engine->setPaused(true);
    QTRY_VERIFY_WITH_TIMEOUT(std::fabs(engine->state().position - 12.0) < 0.05, 5000);

    for (const auto& [delta, keyframe] : {std::pair{5.0, 20.0}, std::pair{-5.0, 10.0}}) {
      QSignalSpy restarted(engine.get(), &PlayerEngine::playbackRestarted);
      QElapsedTimer timer;
      timer.start();
      engine->seekRelative(delta);
      QVERIFY(restarted.wait(5000));
      qInfo("seek %+.0f s: frame ready after %lld ms", delta,
            static_cast<long long>(timer.elapsed()));
      // mpv first reports the requested target, then where playback really is.
      QTRY_VERIFY_WITH_TIMEOUT(std::fabs(engine->state().position - keyframe) < 0.05, 2000);
    }
  }

  void repeatedRelativeSeeksAddUp() {
    REQUIRE_FIXTURE("long_gop.mp4");
    QVERIFY(load(fixture("long_gop.mp4"), 2.0));
    engine->setPaused(true);
    QTRY_VERIFY_WITH_TIMEOUT(std::fabs(engine->state().position - 2.0) < 0.05, 5000);
    // Sent back to back, faster than mpv can seek: 2 + 3 * 5 = 17, rounded forward to 20.
    for (int i = 0; i < 3; ++i) engine->seekRelative(5);
    QTRY_VERIFY_WITH_TIMEOUT(std::fabs(engine->state().position - 20.0) < 0.05, 5000);
  }

  void seekToEndKeepsFileOpen() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().duration > 0, 5000);
    engine->seekAbsolute(engine->state().duration, true);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().eofReached, 5000);
    QVERIFY(engine->state().loaded);  // keep-open: still loaded at the end
  }

  // What keeps the screen on follows these: nothing else tells that a stopped file is gone.
  void stoppingReportsTheEnd() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTRY_VERIFY(awakeNeeded(engine->state(), engine->tracks()) == Awake::Display);
    QSignalSpy ended(engine.get(), &PlayerEngine::fileEnded);
    engine->stop();
    QTRY_COMPARE(ended.size(), 1);
    QVERIFY(!engine->state().loaded);
  }

  void albumCoverIsNoVideo() {
    REQUIRE_FIXTURE("cover.mp3");
    QVERIFY(load(fixture("cover.mp3")));
    QTRY_VERIFY(!engine->tracks().empty());
    QCOMPARE(tracksOf(engine->tracks(), TrackType::Video).size(), std::size_t(1));
    QTRY_VERIFY(awakeNeeded(engine->state(), engine->tracks()) == Awake::System);
  }

  // mpv keeps "pause" across files, and keep-open pauses at the end of each one.
  void openingTheNextVideoPlaysIt() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("multi_audio.mkv");
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().duration > 0, 5000);
    engine->seekAbsolute(engine->state().duration, true);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().eofReached && engine->state().paused, 5000);

    QVERIFY(load(fixture("multi_audio.mkv")));
    QTest::qWait(200);  // a late "paused" from the previous file would arrive here
    QVERIFY(!engine->state().paused);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0.2, 5000);

    engine->setPaused(true);  // paused by the user, e.g. with Backspace
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTest::qWait(200);
    QVERIFY(!engine->state().paused);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0.2, 5000);
  }

  // Picking the subtitle that is already shown must not switch subtitles off in the next file.
  // Another file's would have the wrong choices, and picking one of them would do anything.
  void tracksGoWithTheirFile() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("multi_audio.mkv");
    QTemporaryDir dir;
    for (int i = 0; i < 10; ++i) {
      QVERIFY(load(fixture("h264_aac.mp4")));
      QTRY_COMPARE(tracksOf(engine->tracks(), TrackType::Audio).size(), std::size_t{1});
      std::vector<std::size_t> seen;
      QObject context;
      const auto look = [&] {
        seen.push_back(tracksOf(engine->tracks(), TrackType::Audio).size());
      };
      connect(engine.get(), &PlayerEngine::fileStarted, &context, [&] {
        seen.clear();  // until now it was about the file before
        look();
      });
      connect(engine.get(), &PlayerEngine::fileLoaded, &context, look);
      connect(engine.get(), &PlayerEngine::tracksChanged, &context, look);
      QVERIFY(load(fixture("multi_audio.mkv")));
      QTRY_VERIFY(tracksOf(engine->tracks(), TrackType::Audio).size() > 1);
      // From the start of the file: not known yet, or all of them.
      QVERIFY(std::find(seen.begin(), seen.end(), std::size_t{1}) == seen.end());
    }
    // A clip ordered before they are known has its sound all the same.
    QSignalSpy finished(engine.get(), &PlayerEngine::clipFinished);
    QObject context;
    connect(engine.get(), &PlayerEngine::fileLoaded, &context,
            [&] { engine->saveClip(dir.filePath("early.mp4").toStdString(), 1, 2); });
    QVERIFY(load(fixture("h264_aac.mp4")));
    disconnect(engine.get(), nullptr, &context, nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 60000);
    QVERIFY(finished[0].at(1).toBool());
    QVERIFY(load(dir.filePath("early.mp4")));
    QTRY_COMPARE(tracksOf(engine->tracks(), TrackType::Audio).size(), std::size_t{1});
  }

  void fileSwitchKeepsEmbeddedSubtitles() {
    REQUIRE_FIXTURE("two_subs.mkv");
    REQUIRE_FIXTURE("one_sub.mkv");
    const auto subtitleIn = [this](const char* name) {
      if (!load(fixture(name))) return std::int64_t{0};
      QTest::qWait(300);  // tracks() may still be the file before's
      const Track* t = selectedOf(engine->tracks(), TrackType::Subtitle);
      return t ? t->id : std::int64_t{0};
    };
    QCOMPARE(subtitleIn("two_subs.mkv"), std::int64_t{2});  // Bangla
    QCOMPARE(subtitleIn("one_sub.mkv"), std::int64_t{1});
    QCOMPARE(subtitleIn("two_subs.mkv"), std::int64_t{2});
    engine->selectSubtitleTrack(2);
    QTest::qWait(200);
    QCOMPARE(subtitleIn("one_sub.mkv"), std::int64_t{1});
  }

  void readsChapters() {
    REQUIRE_FIXTURE("chapters.mkv");
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("chapters.mkv")));
    QTRY_COMPARE_WITH_TIMEOUT(engine->chapters().size(), std::size_t{4}, 5000);
    const auto chapters = engine->chapters();
    const char* titles[] = {"Intro", u8"সোনার বাংলা", "", "Q&A <b>end</b>"};
    const double starts[] = {0, 3, 6.5, 9};
    for (std::size_t i = 0; i < 4; ++i) {
      QCOMPARE(chapters[i].title, std::string(titles[i]));
      QVERIFY(chapters[i].start >= 0 && std::fabs(chapters[i].start - starts[i]) < 0.05);
    }
  }

  // Never the previous file's: not at the start of the next one, nor later.
  void chaptersGoWithTheirFile() {
    REQUIRE_FIXTURE("chapters.mkv");
    REQUIRE_FIXTURE("chapters.mp4");
    REQUIRE_FIXTURE("h264_aac.mp4");
    for (int i = 0; i < 6; ++i) {
      QVERIFY(load(fixture(i % 2 ? "chapters.mkv" : "chapters.mp4")));
      QTRY_VERIFY_WITH_TIMEOUT(!engine->chapters().empty(), 5000);
      QObject context;
      bool switched = false, stale = false;
      connect(engine.get(), &PlayerEngine::fileStarted, &context, [&] { switched = true; });
      for (auto signal : {&PlayerEngine::fileStarted, &PlayerEngine::fileLoaded,
                          &PlayerEngine::chaptersChanged, &PlayerEngine::tracksChanged}) {
        connect(engine.get(), signal, &context,
                [&] { stale |= switched && !engine->chapters().empty(); });
      }
      QVERIFY(load(fixture("h264_aac.mp4")));
      QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0.2, 5000);
      QVERIFY(switched && !stale);
    }
    QVERIFY(load(fixture("chapters.mkv")));
    QTRY_VERIFY_WITH_TIMEOUT(!engine->chapters().empty(), 5000);
    engine->stop();
    QTRY_VERIFY_WITH_TIMEOUT(engine->chapters().empty(), 5000);
  }

  // Seeks and waits: until then a report from before the seek may still arrive. The file must be
  // playing already, or this would take its start for the end of the seek.
  bool seekAndWait(double seconds) {
    QSignalSpy restarted(engine.get(), &PlayerEngine::playbackRestarted);
    engine->seekAbsolute(seconds, true);
    return restarted.wait(5000);
  }

  // Lowest and highest position over the next `rounds` jumps back.
  std::pair<double, double> watchLoop(int rounds) {
    double last = engine->state().position, low = last, high = last;
    QObject context;
    connect(engine.get(), &PlayerEngine::positionChanged, &context, [&](double s) {
      if (s < last - 0.4) --rounds;
      last = s;
      low = std::min(low, s);
      high = std::max(high, s);
    });
    return QTest::qWaitFor([&] { return rounds <= 0; }, 20000) ? std::pair{low, high}
                                                               : std::pair{-1.0, -1.0};
  }

  void sectionRepeats() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("multi_audio.mkv");
    QVERIFY(load(fixture("h264_aac.mp4"), 5));
    engine->setLoop(5, -1);  // only a start: goes on
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 6.3, 8000);
    engine->setLoop(5, 6);
    QVERIFY(seekAndWait(5));
    const auto [low, high] = watchLoop(3);
    QVERIFY2(low > 4.9 && high < 6.1, qPrintable(QStringLiteral("%1 %2").arg(low).arg(high)));

    QVERIFY(seekAndWait(7));  // past it: plays on
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 8, 8000);
    QVERIFY(seekAndWait(4.5));  // before it: plays into it and repeats
    const auto [low2, high2] = watchLoop(2);
    QVERIFY2(low2 > 4.4 && high2 < 6.1,
             qPrintable(QStringLiteral("%1 %2").arg(low2).arg(high2)));

    QVERIFY(load(fixture("multi_audio.mkv"), 4.5));
    QVERIFY(engine->state().loopStart < 0 && engine->state().loopEnd < 0);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 6.5, 8000);

    engine->setLoop(7, 9);  // set while the next file is opening: not for that one
    engine->open(fixture("h264_aac.mp4").toStdString(), 6, {});
    engine->setLoop(7, 9);
    QVERIFY(engine->state().loopStart < 0);
  }

  void sectionRepeatsAtTheEnd() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4"), 10));
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().duration > 0 && engine->state().position > 10.1, 5000);
    QSignalSpy ended(engine.get(), &PlayerEngine::eofReachedChanged);
    engine->setLoop(11, engine->state().duration);
    QVERIFY(seekAndWait(11));
    const auto [low, high] = watchLoop(3);
    QVERIFY2(low > 10.9 && high > 11.8, qPrintable(QStringLiteral("%1 %2").arg(low).arg(high)));
    QVERIFY(!engine->state().paused);
    QVERIFY(ended.isEmpty());
    engine->setLoop(-1, -1);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().eofReached && engine->state().paused, 5000);
  }

  // Such a stream can't repeat a section: mpv would hang at its end.
  void tellsWhetherSeekingWorks() {
    REQUIRE_FIXTURE("chapters.mkv");
    QVERIFY(load(fixture("chapters.mkv")));
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().seekable, 5000);

    QFile file(fixture("chapters.mkv"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray body = file.readAll();
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    connect(&server, &QTcpServer::newConnection, &server, [&] {
      QTcpSocket* socket = server.nextPendingConnection();
      connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
      connect(socket, &QTcpSocket::readyRead, socket, [socket, &body] {
        if (!socket->readAll().contains("\r\n\r\n")) return;
        socket->write("HTTP/1.0 200 OK\r\nContent-Type: video/x-matroska\r\n\r\n" + body);
        socket->disconnectFromHost();
      });
    });
    QVERIFY(load(QStringLiteral("http://127.0.0.1:%1/film.mkv").arg(server.serverPort())));
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0.5, 5000);
    QVERIFY(!engine->state().seekable);
    engine->stop();
  }

  void startOptionResumes() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4"), 6.0));
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position >= 5.9, 5000);
    QVERIFY(engine->state().position < 8.0);
  }

  void attachesExternalSubtitlesUnicodePath() {
    const QString video = kUnicodeBase + ".mp4";
    REQUIRE_FIXTURE(video);
    std::vector<SubtitleFile> subs = {
        {fixture(kUnicodeBase + ".bn.srt").toStdString(), "bn.srt", "bn", true},
        {fixture(kUnicodeBase + ".en.srt").toStdString(), "en.srt", "en", false},
        {fixture(kUnicodeBase + ".ass").toStdString(), "ass", "", false},
    };
    QVERIFY(load(fixture(video), 0, subs));
    QTRY_COMPARE_WITH_TIMEOUT(tracksOf(engine->tracks(), TrackType::Subtitle).size(),
                              std::size_t{3}, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(selectedOf(engine->tracks(), TrackType::Subtitle) != nullptr, 5000);
    const Track* sel = selectedOf(engine->tracks(), TrackType::Subtitle);
    QCOMPARE(sel->language, std::string("bn"));
    QVERIFY(sel->external);
    QVERIFY(QString::fromStdString(sel->externalFile).endsWith(".bn.srt"));
  }

  void subtitlesNeverLeakIntoTheNextFile() {
    // Open A with subtitles and immediately replace it with B (no subtitles): mpv never
    // starts A, and A's subtitles must not be attached to B.
    const QString a = kUnicodeBase + ".mp4";
    REQUIRE_FIXTURE(a);
    REQUIRE_FIXTURE("h264_aac.mp4");
    QSignalSpy loaded(engine.get(), &PlayerEngine::fileLoaded);
    engine->open(fixture(a).toStdString(), 0,
                 {{fixture(kUnicodeBase + ".bn.srt").toStdString(), "bn", "bn", true}});
    engine->open(fixture("h264_aac.mp4").toStdString(), 0, {});
    QVERIFY(loaded.wait(10000));
    QTest::qWait(300);
    QVERIFY(tracksOf(engine->tracks(), TrackType::Subtitle).empty());
  }

  void twoSubtitlesAtOnce() {
    REQUIRE_FIXTURE("two_subs.mkv");
    QVERIFY(load(fixture("two_subs.mkv")));  // English, then Bangla, which is preferred here
    QTRY_VERIFY(selectedOf(engine->tracks(), TrackType::Subtitle) != nullptr);
    QCOMPARE(selectedOf(engine->tracks(), TrackType::Subtitle)->id, 2);
    QTRY_VERIFY(engine->state().tracksKnown);
    const auto second = [&]() -> std::int64_t {
      for (const Track* t : tracksOf(engine->tracks(), TrackType::Subtitle)) {
        if (t->secondary) return t->selected ? -1 : t->id;
      }
      return 0;
    };
    const auto mpvHas = [&](const char* sid, const char* secondary) {
      QTest::qWait(150);  // also for a late report, which must not change anything
      char* a = mpv_get_property_string(engine->handle(), "sid");
      char* b = mpv_get_property_string(engine->handle(), "secondary-sid");
      const bool same = QByteArray(a) == sid && QByteArray(b) == secondary;
      mpv_free(a);
      mpv_free(b);
      return same;
    };
    QTRY_VERIFY(engine->state().position > 0);  // or the seek waits for the start only
    engine->setPaused(true);
    QVERIFY(seekAndWait(2));
    const QImage one = picture(true);
    engine->selectSecondSubtitle(1);
    QCOMPARE(second(), 1);
    QVERIFY(mpvHas("2", "1"));
    QCOMPARE(second(), 1);
    const QImage two = picture(true);
    const QRect top(0, 0, 320, 60), bottom(0, 120, 320, 60);
    QVERIFY(two.copy(top) != one.copy(top));
    QCOMPARE(two.copy(bottom), one.copy(bottom));
    engine->setSubtitleCeiling(20);
    QTest::qWait(150);
    const QImage lower = picture(true);
    QVERIFY(lower.copy(0, 0, 320, 20) == one.copy(0, 0, 320, 20));  // below what covers it
    QVERIFY(lower.copy(0, 20, 320, 80) != one.copy(0, 20, 320, 80));

    engine->setSubtitlesVisible(false);
    QTRY_COMPARE(mpvValue("secondary-sub-visibility"), -1.0);  // a flag, no number
    int visible = 1;
    QTRY_VERIFY(mpv_get_property(engine->handle(), "secondary-sub-visibility", MPV_FORMAT_FLAG,
                                 &visible) >= 0 &&
                !visible);
    engine->setSubtitlesVisible(true);

    engine->selectSecondSubtitle(2);  // the first one: not twice
    QCOMPARE(second(), 1);
    engine->selectSubtitleTrack(1);  // the second one becomes the first
    QCOMPARE(second(), 0);
    QVERIFY(mpvHas("1", "no"));
    engine->selectSecondSubtitle(2);
    QVERIFY(mpvHas("1", "2"));
    engine->selectSubtitleTrack(0);
    QCOMPARE(second(), 0);
    QVERIFY(mpvHas("no", "no"));

    engine->selectSubtitleTrack(2);
    engine->selectSecondSubtitle(1);
    QVERIFY(mpvHas("2", "1"));
    QVERIFY(load(fixture("two_subs.mkv")));  // not in the next one by itself
    QTest::qWait(150);
    QCOMPARE(second(), 0);
  }

  void framesOneByOne() {
    REQUIRE_FIXTURE("h264_aac.mp4");  // 25 pictures a second
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTRY_VERIFY(engine->state().position > 0);  // or the seek waits for the start only
    engine->setPaused(true);
    QVERIFY(seekAndWait(3));
    QTest::qWait(100);
    QSignalSpy paused(engine.get(), &PlayerEngine::pausedChanged);
    double at = engine->state().position;
    for (int i = 0; i < 3; ++i) {
      engine->stepFrame(true);
      QTRY_VERIFY2(std::fabs(engine->state().position - at - 0.04) < 0.01,
                   qPrintable(QString::number(engine->state().position - at)));
      at = engine->state().position;
    }
    engine->stepFrame(false);
    QTRY_VERIFY(std::fabs(engine->state().position - at + 0.04) < 0.01);
    QTest::qWait(150);
    QVERIFY(engine->state().paused);
    QVERIFY(paused.isEmpty());  // the play button doesn't flicker
    engine->setPaused(false);
    QTRY_VERIFY(engine->state().position > at + 0.3);  // and plays on
    QVERIFY(!engine->state().paused);
  }

  void audioDelayIsKeptAcrossFiles() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("multi_audio.mkv");
    QVERIFY(load(fixture("h264_aac.mp4")));
    engine->setAudioDelay(-0.15);
    QTRY_VERIFY(std::fabs(mpvValue("audio-delay") + 0.15) < 1e-4);
    QVERIFY(load(fixture("multi_audio.mkv")));
    QTest::qWait(150);
    QVERIFY(std::fabs(mpvValue("audio-delay") + 0.15) < 1e-4);
    QCOMPARE(engine->state().audioDelay, -0.15);
  }

  void thumbnails() {
    REQUIRE_FIXTURE("long_gop.mp4");  // keyframes at 0, 10 and 20 s only
    REQUIRE_FIXTURE("turned.mp4");
    const QSize box(224, 126);
    const auto at = [&](double seconds) {
      const QImage image = pictureAt(fixture("long_gop.mp4"), seconds);
      return image.scaled(box, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
          .convertToFormat(QImage::Format_RGB32);
    };
    const QImage ten = at(10), twenty = at(20);
    QVERIFY(load(fixture("long_gop.mp4")));
    QTRY_VERIFY(engine->state().position > 0);  // or the seek waits for the start only
    engine->setPaused(true);
    QVERIFY(seekAndWait(3));
    QTRY_COMPARE(engine->state().position, 3.0);
    const double position = 3;
    QSignalSpy ready(engine.get(), &PlayerEngine::thumbnailReady);
    const auto wait = [&](int count) {
      return QTest::qWaitFor([&] { return ready.count() >= count; }, 15000);
    };
    const auto last = [&] { return ready.last().at(1).value<QImage>(); };
    engine->requestThumbnail(14, box);
    QVERIFY(wait(1));
    QCOMPARE(ready.last().at(0).toDouble(), 14.0);
    QCOMPARE(last().size(), box);
    QVERIFY2(
        difference(last(), ten) < 12 && difference(last(), twenty) > 2 * difference(last(), ten),
        qPrintable(
            QStringLiteral("%1 %2").arg(difference(last(), ten)).arg(difference(last(), twenty))));
    engine->requestThumbnail(29.9, box);
    QVERIFY(wait(2));
    QVERIFY(difference(last(), twenty) < 12);

    // The mouse is faster: the last place counts, and those in between may be left out.
    ready.clear();
    for (int i = 0; i <= 200; ++i) engine->requestThumbnail(i * 0.1, box);
    QTRY_VERIFY_WITH_TIMEOUT(!ready.isEmpty() && ready.last().at(0).toDouble() == 20.0, 15000);
    QVERIFY(ready.count() < 100);
    engine->requestThumbnail(2, box * 2);  // moved to a screen with more pixels
    QTRY_VERIFY_WITH_TIMEOUT(last().size() == box * 2, 15000);
    QCOMPARE(engine->state().position, position);  // the video itself stayed where it was
    QVERIFY(engine->state().paused);

    // The next one, filmed upright. What was asked for before must not turn up in it.
    engine->requestThumbnail(12, box);
    ready.clear();
    QVERIFY(load(fixture("turned.mp4")));
    engine->requestThumbnail(1, box);
    QVERIFY(wait(1));
    QTest::qWait(100);
    QCOMPARE(ready.count(), 1);
    QVERIFY(std::abs(last().height() - 126) <= 2);
    QVERIFY2(std::abs(last().width() - 71) <= 2, qPrintable(QString::number(last().width())));
    engine->requestThumbnail(1.5, box);  // quitting doesn't wait for long
    QElapsedTimer quitting;
    quitting.start();
    engine.reset();
    QVERIFY(quitting.elapsed() < 3000);
  }

  void thumbnailsOnlyOfPlainVideos() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QTemporaryDir dir;
    const QString odd = dir.filePath("video.xyz");
    QVERIFY(QFile::copy(fixture("h264_aac.mp4"), odd));
    QVERIFY(load(odd));
    QSignalSpy ready(engine.get(), &PlayerEngine::thumbnailReady);
    engine->requestThumbnail(1, {224, 126});
    QCOMPARE(ready.count(), 1);
    QVERIFY(ready[0].at(1).value<QImage>().isNull());
    // Broken in the middle, or gone since: says so instead of waiting for ever.
    const QString gone = dir.filePath("gone.mp4");
    QVERIFY(QFile::copy(fixture("h264_aac.mp4"), gone));
    QVERIFY(load(gone));
    QVERIFY(QFile::rename(gone, dir.filePath("moved.mp4")));
    engine->requestThumbnail(1, {224, 126});
    QVERIFY(ready.count() == 2 || ready.wait(10000));
    QVERIFY(ready[1].at(1).value<QImage>().isNull());
  }

  void subtitleDelayBelongsToOneVideoAndSizeToAll() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("multi_audio.mkv");
    QVERIFY(load(fixture("h264_aac.mp4")));
    engine->setSubtitleDelay(-1.3);
    engine->setSubtitleScale(1.4);
    QTRY_VERIFY(std::fabs(mpvValue("sub-delay") + 1.3) < 1e-4);
    QTRY_VERIFY(std::fabs(mpvValue("sub-scale") - 1.4) < 1e-4);
    QTest::qWait(100);  // mpv's own report must not disturb the value
    QCOMPARE(engine->state().subtitleDelay, -1.3);
    QCOMPARE(engine->state().subtitleScale, 1.4);

    QVERIFY(load(fixture("multi_audio.mkv")));
    QTest::qWait(200);  // a late report about the previous file would arrive here
    QCOMPARE(mpvValue("sub-delay"), 0.0);
    QCOMPARE(engine->state().subtitleDelay, 0.0);
    QCOMPARE(engine->state().subtitleScale, 1.4);

    engine.reset();
    MpvEngine::Options o;
    o.headless = true;
    o.initialSubtitleScale = 1.7;  // the remembered size from the last session
    engine = std::make_unique<MpvEngine>(o);
    QCOMPARE(engine->state().subtitleScale, 1.7);
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTest::qWait(100);
    QCOMPARE(engine->state().subtitleScale, 1.7);
  }

  void pictureOptionsAndTheNextVideo() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("multi_audio.mkv");
    REQUIRE_FIXTURE("cover.mp3");
    const double fromTheFile = mpvValue("video-aspect-override");
    QVERIFY(load(fixture("h264_aac.mp4")));
    engine->setFillScreen(true);
    engine->setZoom(2);
    engine->setAspectRatio(4.0 / 3);
    QTRY_COMPARE(mpvValue("panscan"), 1.0);
    QTRY_COMPARE(mpvValue("video-zoom"), 1.0);  // in powers of two
    QTRY_VERIFY(std::fabs(mpvValue("video-aspect-override") - 4.0 / 3) < 1e-3);
    engine->setAspectRatio(0);
    QTRY_COMPARE(mpvValue("video-aspect-override"), fromTheFile);
    engine->setAspectRatio(2.35);
    QTRY_VERIFY(std::fabs(mpvValue("video-aspect-override") - 2.35) < 1e-3);

    QVERIFY(load(fixture("multi_audio.mkv")));
    QTRY_COMPARE(mpvValue("video-aspect-override"), fromTheFile);
    QTRY_COMPARE(mpvValue("video-zoom"), 0.0);
    QCOMPARE(engine->state().aspectRatio, 0.0);
    QCOMPARE(engine->state().zoom, 1.0);
    QVERIFY(engine->state().fillScreen);  // for every video of the session
    QTRY_COMPARE(mpvValue("panscan"), 1.0);

    QVERIFY(load(fixture("cover.mp3")));
    QTRY_COMPARE(mpvValue("panscan"), 0.0);  // a cover is shown whole
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTRY_COMPARE(mpvValue("panscan"), 1.0);
  }

  void screenshots() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QTemporaryDir dir;
    QFile srt(dir.filePath("s.srt"));
    QVERIFY(srt.open(QIODevice::WriteOnly));
    srt.write("1\n00:00:00,000 --> 00:00:12,000\nHELLO\n");
    srt.close();
    QVERIFY(load(fixture("h264_aac.mp4"), 0, {{srt.fileName().toStdString(), "", "", true}}));
    engine->setPaused(true);
    QTRY_VERIFY(selectedOf(engine->tracks(), TrackType::Subtitle) != nullptr);
    QTRY_VERIFY(!picture(true).isNull() && picture(true) != picture(false));  // both are there
    engine->setSubtitlesVisible(true);

    QSignalSpy finished(engine.get(), &PlayerEngine::screenshotFinished);
    const auto take = [&](const QString& name) {
      const QString path = dir.filePath(name);
      finished.clear();
      engine->takeScreenshot(path.toStdString());
      if (!QTest::qWaitFor([&] { return !finished.isEmpty(); }, 10000)) return QImage();
      if (finished.first().at(0).toString() != path) return QImage();
      if (!finished.first().at(1).toBool()) return QImage();
      return QImage(path).convertToFormat(QImage::Format_RGB32);
    };
    // mpv must take the name as it is, not as one of its patterns.
    const QImage with = take(kUnicodeBase + QStringLiteral(" ${path} %n $$.png"));
    QVERIFY(!with.isNull());
    engine->setSubtitlesVisible(false);
    const QImage without = take(QStringLiteral("without.png"));
    QCOMPARE(without.size(), with.size());
    QVERIFY(without != with);

    QVERIFY(take(QStringLiteral("no such folder/x.png")).isNull());
    QCOMPARE(finished.size(), 1);
    QCOMPARE(finished.first().at(1).toBool(), false);
  }

  // --- Clips --------------------------------------------------------------------------------

  // Saves one of the open file and says whether that worked.
  bool saveClip(const QString& path, double start, double end) {
    QSignalSpy finished(engine.get(), &PlayerEngine::clipFinished);
    engine->saveClip(path.toStdString(), start, end);
    if (!QTest::qWaitFor([&] { return !finished.isEmpty(); }, 60000)) return false;
    return finished.first().at(0).toString() == path && finished.first().at(1).toBool();
  }

  // Opens a file and returns its picture at that time, with subtitles if it has any.
  QImage pictureAt(const QString& path, double seconds) {
    if (!load(path)) return {};
    if (!QTest::qWaitFor([&] { return engine->state().position > 0; }, 5000)) return {};
    engine->setPaused(true);
    if (!seekAndWait(seconds)) return {};
    // That may have been another restart, from just before the seek. mpv itself knows.
    const auto isThere = [&] {
      int seeking = 1;
      mpv_get_property(engine->handle(), "seeking", MPV_FORMAT_FLAG, &seeking);
      return !seeking && std::fabs(mpvValue("time-pos") - seconds) < 0.1;
    };
    if (!QTest::qWaitFor(isThere, 5000)) return {};
    return picture(true);
  }

  static double difference(const QImage& a, const QImage& b) {  // 0..255; -1: other sizes
    if (a.isNull() || a.size() != b.size()) return -1;
    double sum = 0;
    for (int y = 0; y < a.height(); ++y) {
      for (int x = 0; x < a.width(); ++x) {
        const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
        sum += std::abs(qRed(p) - qRed(q)) + std::abs(qGreen(p) - qGreen(q)) +
               std::abs(qBlue(p) - qBlue(q));
      }
    }
    return sum / (3.0 * a.width() * a.height());
  }

  void clipStartsAndEndsWhereItShould() {
    REQUIRE_FIXTURE("long_gop.mp4");  // keyframes at 0, 10 and 20 s only
    QTemporaryDir dir;
    const QString clip = dir.filePath(kUnicodeBase + QStringLiteral(" 100% ${path}.mp4"));
    QVERIFY(load(fixture("long_gop.mp4")));
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0.2, 5000);
    QSignalSpy progress(engine.get(), &PlayerEngine::clipProgress);
    const double before = engine->state().position;
    QVERIFY(saveClip(clip, 13, 17));
    QVERIFY(!progress.isEmpty());
    for (const auto& p : progress) QVERIFY(p.at(0).toDouble() >= 0 && p.at(0).toDouble() <= 1);
    QVERIFY(engine->state().position > before);  // playback went on

    const QImage expected = pictureAt(fixture("long_gop.mp4"), 13.5);
    const QImage later = pictureAt(fixture("long_gop.mp4"), 14.5);
    const QImage actual = pictureAt(clip, 0.5);
    QVERIFY2(std::fabs(engine->state().duration - 4) < 0.15,
             qPrintable(QString::number(engine->state().duration)));
    const Track* video = selectedOf(engine->tracks(), TrackType::Video);
    const Track* audio = selectedOf(engine->tracks(), TrackType::Audio);
    QVERIFY(video && video->codec == "h264");
    QVERIFY(audio && audio->codec == "aac");
    const double same = difference(expected, actual), other = difference(expected, later);
    QVERIFY2(same >= 0 && same < other / 3,
             qPrintable(QStringLiteral("%1 %2").arg(same).arg(other)));
  }

  void clipHasTheChosenSoundAndSubtitles() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("two_subs.mkv");
    REQUIRE_FIXTURE("multi_audio.mkv");
    QTemporaryDir dir;
    QFile srt(dir.filePath("s.srt"));
    QVERIFY(srt.open(QIODevice::WriteOnly));
    srt.write("1\n00:00:00,000 --> 00:00:12,000\nHELLO HELLO HELLO\n");
    srt.close();
    const std::vector<SubtitleFile> subs = {{srt.fileName().toStdString(), "", "", true}};

    // From a file next to a video that has two of its own.
    QVERIFY(load(fixture("two_subs.mkv"), 0, subs));
    QTRY_VERIFY(selectedOf(engine->tracks(), TrackType::Subtitle) != nullptr &&
                selectedOf(engine->tracks(), TrackType::Subtitle)->external);
    engine->setSubtitlesVisible(true);
    QVERIFY(saveClip(dir.filePath("with.mp4"), 5, 7));
    engine->setSubtitlesVisible(false);
    QVERIFY(saveClip(dir.filePath("without.mp4"), 5, 7));
    engine->setSubtitlesVisible(true);
    engine->selectSubtitleTrack(2);  // Bangla, from 5 to 9 s
    QVERIFY(saveClip(dir.filePath("bangla.mp4"), 5, 7));

    // What the player shows at that time, and what the clips have there.
    engine->setPaused(true);
    QVERIFY(seekAndWait(6));
    QTRY_COMPARE(selectedOf(engine->tracks(), TrackType::Subtitle)->id, 2);
    std::array<QImage, 3> shown, saved;
    shown[2] = picture(true);
    shown[1] = picture(false);
    engine->selectSubtitleTrack(3);  // the file
    QTRY_VERIFY(picture(true) != shown[2] && picture(true) != shown[1]);
    shown[0] = picture(true);
    const char* names[] = {"with.mp4", "without.mp4", "bangla.mp4"};
    for (std::size_t i = 0; i < saved.size(); ++i) {
      saved[i] = pictureAt(dir.filePath(names[i]), 1);
      QVERIFY(!selectedOf(engine->tracks(), TrackType::Subtitle));  // part of the picture
    }
    for (std::size_t i = 0; i < saved.size(); ++i) {
      const QRect text(120, 158, 80, 16);
      const double same = difference(saved[i].copy(text), shown[i].copy(text));
      QCOMPARE(saved[i].size(), shown[i].size());
      for (std::size_t j = 0; j < shown.size(); ++j) {
        const double other = difference(saved[i].copy(text), shown[j].copy(text));
        QVERIFY2(i == j || same < other / 2,
                 qPrintable(QStringLiteral("%1 %2: %3 %4").arg(i).arg(j).arg(same).arg(other)));
      }
    }

    // The 5.1 track, as stereo. The other two are a 440 and an 880 Hz tone.
    QVERIFY(load(fixture("multi_audio.mkv")));
    QTRY_VERIFY(selectedOf(engine->tracks(), TrackType::Audio) != nullptr);
    engine->selectAudioTrack(2);
    QVERIFY(saveClip(dir.filePath("sound.mp4"), 2, 4));
    QVERIFY(load(dir.filePath("sound.mp4")));
    QTRY_COMPARE(tracksOf(engine->tracks(), TrackType::Audio).size(), std::size_t{1});
    QTRY_VERIFY(selectedOf(engine->tracks(), TrackType::Audio) != nullptr);
    QCOMPARE(selectedOf(engine->tracks(), TrackType::Audio)->channels, 2);
  }

  void clipHasBothSubtitles() {
    REQUIRE_FIXTURE("two_subs.mkv");
    REQUIRE_FIXTURE(kUnicodeBase + ".bn.srt");
    QTemporaryDir dir;
    // One inside the video and one from a file, both from 0.5 to 4 s.
    QVERIFY(load(fixture("two_subs.mkv"), 0,
                 {{fixture(kUnicodeBase + ".bn.srt").toStdString(), "", "bn", false}}));
    QTRY_COMPARE(tracksOf(engine->tracks(), TrackType::Subtitle).size(), std::size_t{3});
    engine->selectSubtitleTrack(1);
    QVERIFY(saveClip(dir.filePath("one.mp4"), 1, 2));
    engine->selectSecondSubtitle(3);
    QVERIFY(saveClip(dir.filePath("two.mp4"), 1, 2));
    engine->selectSubtitleTrack(3);
    engine->selectSecondSubtitle(1);
    QVERIFY(saveClip(dir.filePath("swapped.mp4"), 1, 2));
    const QImage one = pictureAt(dir.filePath("one.mp4"), 0.5);
    const QImage two = pictureAt(dir.filePath("two.mp4"), 0.5);
    const QImage swapped = pictureAt(dir.filePath("swapped.mp4"), 0.5);
    const QRect top(0, 0, 320, 60), bottom(0, 120, 320, 60);
    const auto differ = [](const QImage& a, const QImage& b, const QRect& r) {
      return difference(a.copy(r), b.copy(r)) > 0.5;
    };
    QVERIFY(differ(one, two, top) && !differ(one, two, bottom));
    QVERIFY(differ(one, swapped, top) && differ(one, swapped, bottom));
    QVERIFY(differ(two, swapped, top));
  }

  // Phones film sideways and only note it down.
  void clipOfATurnedVideoIsUpright() {
    REQUIRE_FIXTURE("turned.mp4");
    QTemporaryDir dir;
    QVERIFY(load(fixture("turned.mp4")));
    QVERIFY(saveClip(dir.filePath("t.mp4"), 0.5, 1.5));
    const QImage expected = pictureAt(fixture("turned.mp4"), 1);
    const QImage actual = pictureAt(dir.filePath("t.mp4"), 0.5);
    QCOMPARE(actual.size(), QSize(180, 320));
    const double d = difference(expected, actual);
    QVERIFY2(d >= 0 && d < 5, qPrintable(QString::number(d)));
  }

  void clipOfRgbKeepsItsColours() {
    REQUIRE_FIXTURE("rgb.mkv");
    QTemporaryDir dir;
    QVERIFY(load(fixture("rgb.mkv")));
    QVERIFY(saveClip(dir.filePath("r.mp4"), 0, 1.2));
    const QImage expected = pictureAt(fixture("rgb.mkv"), 0.6);
    const QImage actual = pictureAt(dir.filePath("r.mp4"), 0.6);
    const QPoint green(300, 500);
    QVERIFY(!expected.isNull() && !actual.isNull());
    const QColor want = expected.pixelColor(green), have = actual.pixelColor(green);
    QVERIFY2(std::abs(want.green() - have.green()) < 12 && std::abs(want.red() - have.red()) < 12 &&
                 std::abs(want.blue() - have.blue()) < 12,
             qPrintable(want.name() + ' ' + have.name()));
  }

  // The sound of some files ends early, for example before silent credits.
  void clipWhereTheSoundIsOver() {
    REQUIRE_FIXTURE("short_sound.mkv");
    QTemporaryDir dir;
    QVERIFY(load(fixture("short_sound.mkv")));
    QTRY_VERIFY(selectedOf(engine->tracks(), TrackType::Audio) != nullptr);
    QVERIFY(saveClip(dir.filePath("across.mp4"), 3, 8));
    QVERIFY(saveClip(dir.filePath("after.mp4"), 8, 11));
    QVERIFY(load(dir.filePath("across.mp4")));
    // Until they are reported, both are still the video's before: 12 s long.
    QTRY_VERIFY(std::fabs(engine->state().duration - 5) < 0.5);
    QTRY_VERIFY(selectedOf(engine->tracks(), TrackType::Audio) != nullptr);
    QVERIFY(load(dir.filePath("after.mp4")));
    QTRY_VERIFY(std::fabs(engine->state().duration - 3) < 0.5);
    QTRY_VERIFY(tracksOf(engine->tracks(), TrackType::Audio).empty());
  }

  void clipIsNeverSilentlyIncomplete() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("truncated.mkv");
    QTemporaryDir dir;
    QFile srt(dir.filePath("s.srt"));
    QVERIFY(srt.open(QIODevice::WriteOnly));
    srt.write("1\n00:00:00,000 --> 00:00:12,000\nHELLO HELLO HELLO\n");
    srt.close();
    const std::string file = srt.fileName().toStdString();
    // The same file twice, as after dropping it on the window once more.
    QVERIFY(load(fixture("h264_aac.mp4"), 0, {{file, "", "", false}, {file, "", "", true}}));
    QTRY_COMPARE(tracksOf(engine->tracks(), TrackType::Subtitle).size(), std::size_t{2});
    QTRY_VERIFY(selectedOf(engine->tracks(), TrackType::Subtitle) != nullptr);
    engine->selectSubtitleTrack(2);  // mpv loads both at once: either may be the first
    QCOMPARE(selectedOf(engine->tracks(), TrackType::Subtitle)->id, 2);
    QVERIFY(saveClip(dir.filePath("twice.mp4"), 5, 7));
    QVERIFY(srt.remove());  // the player still shows it
    QVERIFY(!saveClip(dir.filePath("gone.mp4"), 5, 7));
    QVERIFY(!QFile::exists(dir.filePath("gone.mp4")));
    const QRect text(120, 158, 80, 16);
    const QImage plain = pictureAt(fixture("h264_aac.mp4"), 6);
    const QImage clip = pictureAt(dir.filePath("twice.mp4"), 1);
    QVERIFY(difference(clip.copy(text), plain.copy(text)) > 10);

    QVERIFY(load(fixture("truncated.mkv")));  // about 7 of 12 s
    QVERIFY(!saveClip(dir.filePath("short.mp4"), 2, 12));
  }

  // 10 bits and an odd size: H.264 as everybody can play it has neither.
  void clipPlaysEverywhere() {
    REQUIRE_FIXTURE("odd10.mkv");
    QTemporaryDir dir;
    QVERIFY(load(fixture("odd10.mkv")));
    QVERIFY(saveClip(dir.filePath("o.mp4"), 0, 1));
    QVERIFY(load(dir.filePath("o.mp4")));
    QTRY_COMPARE(mpvValue("video-params/w"), 160.0);
    QTRY_COMPARE(mpvValue("video-params/h"), 90.0);
    char* format = mpv_get_property_string(engine->handle(), "video-params/pixelformat");
    const QByteArray pixels(format);
    mpv_free(format);
    QCOMPARE(pixels, QByteArray("yuv420p"));
  }

  void oneClipAtATimeAndCancelling() {
    REQUIRE_FIXTURE("long_gop.mp4");
    REQUIRE_FIXTURE("h264_aac.mp4");
    QTemporaryDir dir;
    const QString first = dir.filePath("1.mp4"), second = dir.filePath("2.mp4");
    QSignalSpy finished(engine.get(), &PlayerEngine::clipFinished);
    engine->saveClip(first.toStdString(), 0, 10);  // nothing is open
    QCOMPARE(finished.size(), 1);
    QCOMPARE(finished.takeFirst().at(1).toBool(), false);

    QVERIFY(load(fixture("long_gop.mp4")));
    engine->saveClip(first.toStdString(), 0, 30);
    engine->saveClip(second.toStdString(), 0, 30);
    QCOMPARE(finished.size(), 1);
    QCOMPARE(finished.takeFirst().at(0).toString(), second);
    engine->cancelClip();
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
    QCOMPARE(finished.first().at(0).toString(), first);
    QCOMPARE(finished.takeFirst().at(1).toBool(), false);
    QVERIFY(QDir(dir.path()).isEmpty());

    // Another video opens: the clip is still of the first one.
    engine->saveClip(first.toStdString(), 20, 22);
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 30000);
    QVERIFY(finished.takeFirst().at(1).toBool());

    QVERIFY(!saveClip(dir.filePath("no such folder/x.mp4"), 0, 2));

    engine->saveClip(second.toStdString(), 0, 12);  // quitting leaves no half of one
    engine.reset();
    QVERIFY(!QFile::exists(second));
  }

  void quittingLeavesNoEmptyScreenshot() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QTemporaryDir dir;
    QVERIFY(load(fixture("h264_aac.mp4")));
    for (int i = 0; i < 5; ++i) {
      QFile file(dir.filePath(QStringLiteral("%1.png").arg(i)));
      QVERIFY(file.open(QIODevice::WriteOnly));  // as the app reserves a name
      file.close();
      engine->takeScreenshot(file.fileName().toStdString());
    }
    engine.reset();
    for (const QFileInfo& file : QDir(dir.path()).entryInfoList(QDir::Files)) {
      QVERIFY2(!QImage(file.filePath()).isNull(), qPrintable(file.fileName()));
    }
  }

  void subtitleSizeKeepsSignsInPlace() {
    // A styled file with ordinary dialogue at the bottom and a sign placed at the top left.
    REQUIRE_FIXTURE("h264_aac.mp4");
    QTemporaryDir dir;
    QFile ass(dir.filePath("signs.ass"));
    QVERIFY(ass.open(QIODevice::WriteOnly));
    ass.write("[Script Info]\nScriptType: v4.00+\nPlayResX: 320\nPlayResY: 180\n"
              "[V4+ Styles]\nFormat: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, "
              "OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, "
              "Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, "
              "Encoding\nStyle: Default,sans-serif,16,&H00FFFFFF,&H00FFFFFF,&H00000000,&H00000000,"
              "0,0,0,0,100,100,0,0,1,1,0,2,10,10,10,1\n"
              "[Events]\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, "
              "Text\nDialogue: 0,0:00:00.00,0:00:10.00,Default,,0,0,0,,Hello\n"
              "Dialogue: 0,0:00:00.00,0:00:10.00,Default,,0,0,0,,{\\an7\\pos(20,20)}EXIT\n");
    ass.close();
    QVERIFY(load(fixture("h264_aac.mp4")));
    engine->setPaused(true);
    engine->addSubtitleFile(ass.fileName().toStdString(), true, "signs", "");
    QTRY_VERIFY_WITH_TIMEOUT(selectedOf(engine->tracks(), TrackType::Subtitle) != nullptr, 5000);

    // Where the text is, in the top or the bottom half. Both pictures are taken anew each time:
    // the video may still have been starting at the previous ones.
    const auto textRect = [this](bool top) {
      const QImage plain = picture(false), shot = picture(true);
      QRect r;
      if (plain.size() != shot.size()) return r;
      for (int y = top ? 0 : shot.height() / 2; y < (top ? shot.height() / 2 : shot.height()); ++y) {
        for (int x = 0; x < shot.width(); ++x) {
          if (shot.pixel(x, y) != plain.pixel(x, y)) r |= QRect(x, y, 1, 1);
        }
      }
      return r;
    };
    QTRY_VERIFY(!textRect(true).isEmpty() && textRect(true).height() < 40);
    const QRect sign = textRect(true), dialogue = textRect(false);
    QVERIFY(!dialogue.isEmpty() && dialogue.height() < 40);
    engine->setSubtitleScale(1.5);
    // By width: in the few pixels of height, the outline that differs between mpv versions counts
    // too much.
    QTRY_VERIFY(textRect(false).width() > dialogue.width() * 1.25);
    QCOMPARE(textRect(true), sign);

    // Lifted above the control bar, as big as it gets.
    engine->setSubtitleScale(2);
    QTRY_VERIFY(textRect(false).width() > dialogue.width() * 1.5);
    const int bottom = textRect(false).bottom();
    engine->setSubtitleFloor(85);
    QTRY_VERIFY(textRect(false).bottom() <= bottom - 20);  // 15 % of the 170 above the margin, in steps of 2
    QVERIFY(textRect(false).width() > dialogue.width() * 1.5);
  }

  // mpv loads the files side by side. The one meant to be on at the start may come last.
  void aPickedSubtitleStaysWhenASlowerFileArrives_data() {
    QTest::addColumn<bool>("off");
    QTest::newRow("another one") << false;
    QTest::newRow("off") << true;
  }

  void aPickedSubtitleStaysWhenASlowerFileArrives() {
    QFETCH(bool, off);
    REQUIRE_FIXTURE("h264_aac.mp4");
    QTemporaryDir dir;
    QFile slow(dir.filePath("slow.srt")), quick(dir.filePath("quick.srt"));
    QVERIFY(slow.open(QIODevice::WriteOnly) && quick.open(QIODevice::WriteOnly));
    QByteArray lines;
    for (int i = 0; i < 300000; ++i) {
      const QByteArray s = QByteArray::number(i % 60).rightJustified(2, '0');
      const QByteArray m = QByteArray::number(i / 60 % 60).rightJustified(2, '0');
      const QByteArray h = QByteArray::number(i / 3600).rightJustified(2, '0');
      const QByteArray at = h + ':' + m + ':' + s;
      lines += QByteArray::number(i + 1) + '\n' + at + ",000 --> " + at + ",900\nslow\n\n";
    }
    slow.write(lines);
    slow.close();
    quick.write("1\n00:00:00,000 --> 00:00:12,000\nquick\n");
    quick.close();
    const auto nameOf = [](const Track& t) {  // on Windows mpv turns the slashes round
      return QString::fromStdString(t.externalFile).section(QRegularExpression("[/\\\\]"), -1);
    };
    const auto idOf = [&](const QFile& file) -> std::int64_t {
      for (const Track* t : tracksOf(engine->tracks(), TrackType::Subtitle)) {
        if (nameOf(*t) == QFileInfo(file).fileName()) return t->id;
      }
      return 0;
    };
    QVERIFY(load(fixture("h264_aac.mp4"), 0,
                 {{slow.fileName().toStdString(), "", "en", true},
                  {quick.fileName().toStdString(), "", "fr", false}}));
    QTRY_VERIFY_WITH_TIMEOUT(idOf(quick) > 0, 10000);
    if (idOf(slow) > 0) QSKIP("the large file was not slower");
    const std::int64_t wanted = off ? 0 : idOf(quick);
    engine->selectSubtitleTrack(wanted);
    QTRY_VERIFY_WITH_TIMEOUT(idOf(slow) > 0, 30000);
    QTest::qWait(500);
    const Track* now = selectedOf(engine->tracks(), TrackType::Subtitle);
    QCOMPARE(now ? now->id : 0, wanted);
    QCOMPARE(mpvText("sid"), off ? QByteArray("no") : QByteArray::number(qlonglong{wanted}));
    // One the user adds is still shown at once.
    engine->addSubtitleFile(fixture("lines.srt").toStdString(), true, "", "");
    QTRY_VERIFY(selectedOf(engine->tracks(), TrackType::Subtitle) &&
                nameOf(*selectedOf(engine->tracks(), TrackType::Subtitle)) == "lines.srt");
    QTest::qWait(300);
    QVERIFY(selectedOf(engine->tracks(), TrackType::Subtitle)->id != wanted);
  }

  // --- Going from one subtitle line to another ---------------------------------------------------

  // The lines in lines.srt and lines.mkv start at 1, 3, 5, 6, 20 and 25 s.
  bool atLine(double start, double end) {
    return QTest::qWaitFor(
        [&] {
          const auto& s = engine->state();
          return std::fabs(s.lineStart - start) < 0.02 && std::fabs(s.lineEnd - end) < 0.02 &&
                 s.position > start - 0.05 && s.position < end + 0.3;
        },
        8000);
  }
  QString lineNow() const {
    const auto& s = engine->state();
    return QStringLiteral("line %1..%2 at %3").arg(s.lineStart).arg(s.lineEnd).arg(s.position);
  }
#define AT_LINE(start, end) QVERIFY2(atLine(start, end), qPrintable(lineNow()))

  bool loadLines(bool inside) {
    std::vector<SubtitleFile> subs;
    if (!inside) subs.push_back({fixture("lines.srt").toStdString(), "", "", true});
    return load(fixture(inside ? "lines.mkv" : "long_gop.mp4"), 0, subs) &&
           QTest::qWaitFor(
               [&] {
                 return selectedOf(engine->tracks(), TrackType::Subtitle) &&
                        engine->state().position > 0;
               },
               8000);
  }

  void subtitleLines_data() {
    QTest::addColumn<bool>("inside");
    QTest::addColumn<bool>("paused");
    QTest::newRow("a file, playing") << false << false;
    QTest::newRow("a file, paused") << false << true;
    QTest::newRow("in the video, playing") << true << false;
    QTest::newRow("in the video, paused") << true << true;
  }

  void subtitleLines() {
    QFETCH(bool, inside);
    QFETCH(bool, paused);
    REQUIRE_FIXTURE("lines.mkv");
    QVERIFY(loadLines(inside));
    engine->setPaused(paused);
    QSignalSpy missing(engine.get(), &PlayerEngine::subtitleLineMissing);
    engine->seekSubtitleLine(1);
    AT_LINE(1, 2);
    engine->seekSubtitleLine(1);
    AT_LINE(3, 4);
    engine->seekSubtitleLine(1);  // pressed twice, quickly: none is lost
    engine->seekSubtitleLine(1);
    AT_LINE(6, 7);
    engine->seekSubtitleLine(-1);
    AT_LINE(5, 5.6);
    engine->seekSubtitleLine(1);
    AT_LINE(6, 7);
    engine->seekSubtitleLine(1);  // 13 s without any
    AT_LINE(20, 21);
    engine->seekSubtitleLine(1);
    AT_LINE(25, 26);
    QCOMPARE(missing.count(), 0);
    engine->seekSubtitleLine(1);
    QTRY_COMPARE_WITH_TIMEOUT(missing.count(), 1, 8000);
    QCOMPARE(missing.last().at(0).toBool(), true);
    QVERIFY(engine->state().position < 29);  // it stayed there
    engine->seekSubtitleLine(-1);            // and still works
    // While it played on, the last line may have ended: then that is the previous one.
    QTRY_VERIFY2_WITH_TIMEOUT(
        engine->state().position < 21.3 || (!paused && engine->state().position < 26),
        qPrintable(lineNow()), 8000);
    QCOMPARE(engine->state().paused, paused);
  }

  void subtitleLinesAtTheStart() {
    REQUIRE_FIXTURE("lines.mkv");
    QVERIFY(loadLines(true));
    engine->setPaused(true);
    engine->seekSubtitleLine(1);
    AT_LINE(1, 2);
    QSignalSpy missing(engine.get(), &PlayerEngine::subtitleLineMissing);
    engine->seekSubtitleLine(-1);
    QTRY_COMPARE_WITH_TIMEOUT(missing.count(), 1, 8000);
    QCOMPARE(missing.last().at(0).toBool(), false);
    AT_LINE(1, 2);
    // Forth and back before mpv got anywhere.
    engine->seekSubtitleLine(1);
    engine->seekSubtitleLine(1);
    engine->seekSubtitleLine(-1);
    AT_LINE(3, 4);
  }

  void subtitleLinesFollowTheDelay() {
    REQUIRE_FIXTURE("lines.mkv");
    QVERIFY(loadLines(false));
    engine->setPaused(true);
    engine->setSubtitleDelay(0.7);
    engine->seekSubtitleLine(1);
    AT_LINE(1.7, 2.7);
    engine->seekSubtitleLine(1);
    AT_LINE(3.7, 4.7);
    engine->setSubtitleDelay(-0.5);  // the line is somewhere else now
    engine->seekSubtitleLine(1);
    AT_LINE(4.5, 5.1);
  }

  void subtitleLinesBelongToOneVideo() {
    REQUIRE_FIXTURE("lines.mkv");
    REQUIRE_FIXTURE("multi_audio.mkv");
    QVERIFY(loadLines(false));
    engine->seekSubtitleLine(1);
    AT_LINE(1, 2);
    QSignalSpy missing(engine.get(), &PlayerEngine::subtitleLineMissing);
    engine->seekSubtitleLine(1);  // on its way when the next video comes
    engine->seekSubtitleLine(1);
    QVERIFY(load(fixture("multi_audio.mkv")));
    QTRY_VERIFY(engine->state().position > 0);
    QTest::qWait(500);
    QVERIFY(engine->state().lineStart < 0 && engine->state().lineEnd < 0);
    QCOMPARE(missing.count(), 0);
    QVERIFY(engine->state().position < 3);
    engine->seekSubtitleLine(1);  // there are no subtitles at all
    QTRY_COMPARE_WITH_TIMEOUT(missing.count(), 1, 8000);
  }

  // --- How subtitles look
  // -------------------------------------------------------------------------

  void subtitleLook() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QTemporaryDir dir;
    QFile srt(dir.filePath("s.srt"));
    QVERIFY(srt.open(QIODevice::WriteOnly));
    srt.write("1\n00:00:00,000 --> 00:00:12,000\nHELLO\n");
    srt.close();
    const std::vector<SubtitleFile> subs = {{srt.fileName().toStdString(), "", "", true}};
    QVERIFY(load(fixture("h264_aac.mp4"), 0, subs));
    engine->setPaused(true);
    engine->setSubtitleScale(2.5);  // enough of it to see its colour

    struct Seen {
      QRect text;
      int yellow = 0, black = 0;
    };
    const auto look = [this] {
      Seen seen;
      const QImage plain = picture(false), shot = picture(true);
      if (plain.size() != shot.size()) return seen;
      for (int y = 0; y < shot.height(); ++y) {
        for (int x = 0; x < shot.width(); ++x) {
          const QRgb p = shot.pixel(x, y);
          if (p == plain.pixel(x, y)) continue;
          seen.text |= QRect(x, y, 1, 1);
          seen.yellow += qRed(p) > 150 && qGreen(p) > 130 && qBlue(p) < qGreen(p) - 50;
          seen.black += qRed(p) < 12 && qGreen(p) < 12 && qBlue(p) < 12;
        }
      }
      return seen;
    };
    QTRY_VERIFY(look().text.height() > 12);
    const Seen normal = look();
    QVERIFY(normal.text.top() > 90);

    chobi::core::SubtitleLook wanted;
    wanted.color = chobi::core::indexOfKey(chobi::core::kSubtitleColors, "yellow");
    engine->setSubtitleLook(wanted);
    QTRY_VERIFY(look().yellow > normal.yellow + 20);
    wanted.background = chobi::core::indexOfKey(chobi::core::kSubtitleBackgrounds, "black");
    engine->setSubtitleLook(wanted);
    QTRY_VERIFY(look().black > normal.black + 100);
    wanted.lift = 40;
    engine->setSubtitleLook(wanted);
    QTRY_VERIFY(look().text.bottom() < normal.text.bottom() - 50);
    const Seen all = look();

    // The control bar pushes them up only if they aren't higher already.
    engine->setSubtitleFloor(85);
    QTest::qWait(100);
    QCOMPARE(look().text, all.text);
    engine->setSubtitleFloor(100);

    // A clip has them the same way, and so does the next video.
    QVERIFY(saveClip(dir.filePath("look.mp4"), 1, 2));
    const QImage plain = pictureAt(fixture("h264_aac.mp4"), 1.5);
    const QImage saved = pictureAt(dir.filePath("look.mp4"), 0.5);
    QVERIFY(load(fixture("h264_aac.mp4"), 1.5, subs));
    engine->setPaused(true);
    QTRY_COMPARE(look().text, all.text);
    QVERIFY(look().yellow > normal.yellow + 20);
    const QRect area = all.text;
    // Where the picture itself doesn't move, whenever it was paused.
    const double same = difference(saved.copy(area), picture(true).copy(area));
    const double without = difference(saved.copy(area), plain.copy(area));
    QVERIFY2(same >= 0 && same < without / 3,
             qPrintable(QStringLiteral("%1 %2").arg(same).arg(without)));

    engine->setSubtitleLook({});
    QVERIFY(load(fixture("h264_aac.mp4"), 0, subs));
    engine->setPaused(true);
    QTRY_COMPARE(look().text, normal.text);
  }

  void subtitleLookFromTheStart() {
    engine.reset();
    MpvEngine::Options o;
    o.headless = true;
    o.initialSubtitleLook.color = 1;
    o.initialSubtitleLook.background = 1;
    o.initialSubtitleLook.lift = 20;
    engine = std::make_unique<MpvEngine>(o);
    QVERIFY(engine->isValid());
    QVERIFY(engine->state().subtitleLook == o.initialSubtitleLook);
    QCOMPARE(mpvText("sub-border-style"), QByteArray("background-box"));
    QCOMPARE(mpvText("sub-color").toUpper(), QByteArray("#FFFFE14D"));
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTRY_COMPARE(mpvValue("sub-pos"), 80.0);
  }

  // --- The picture
  // --------------------------------------------------------------------------------

  void rotation_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<int>("degrees");
    QTest::addColumn<QSize>("size");
    QTest::newRow("90") << "h264_aac.mp4" << 90 << QSize(180, 320);
    QTest::newRow("180") << "h264_aac.mp4" << 180 << QSize(320, 180);
    QTest::newRow("270") << "h264_aac.mp4" << 270 << QSize(180, 320);
    QTest::newRow("turned by the phone too") << "turned.mp4" << 90 << QSize(320, 180);
  }

  // Pictures and clips are as the user turned the video, and so are the previews.
  void rotation() {
    QFETCH(QString, name);
    QFETCH(int, degrees);
    QFETCH(QSize, size);
    REQUIRE_FIXTURE(name);
    const QImage plain = pictureAt(fixture(name), 1);
    QVERIFY(!plain.isNull());
    engine->setRotation(degrees);
    QCOMPARE(engine->state().rotation, degrees);
    QTRY_COMPARE(picture(true).size(), size);
    const QImage expected =
        plain.transformed(QTransform().rotate(degrees)).convertToFormat(QImage::Format_RGB32);
    QTRY_VERIFY2(difference(picture(true), expected) < 6,
                 qPrintable(QString::number(difference(picture(true), expected))));

    QTemporaryDir dir;
    QSignalSpy shot(engine.get(), &PlayerEngine::screenshotFinished);
    engine->takeScreenshot(dir.filePath("shot.png").toStdString());
    QVERIFY(shot.count() == 1 || shot.wait(10000));
    QCOMPARE(QImage(dir.filePath("shot.png")).size(), size);

    QSignalSpy ready(engine.get(), &PlayerEngine::thumbnailReady);
    engine->requestThumbnail(1, {160, 160});
    QVERIFY(ready.count() == 1 || ready.wait(15000));
    const QImage thumbnail = ready.last().at(1).value<QImage>();
    QVERIFY(!thumbnail.isNull());
    QCOMPARE(thumbnail.width() > thumbnail.height(), size.width() > size.height());

    QVERIFY(saveClip(dir.filePath("turned.mp4"), 0.5, 1.5));
    const QImage saved = pictureAt(dir.filePath("turned.mp4"), 0.5);
    QCOMPARE(engine->state().rotation, 0);  // a video of its own
    QCOMPARE(saved.size(), size);
    QVERIFY2(difference(saved, expected) < 8,
             qPrintable(QString::number(difference(saved, expected))));
  }

  void subtitlesStayUprightInATurnedVideo() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QTemporaryDir dir;
    QFile srt(dir.filePath("s.srt"));
    QVERIFY(srt.open(QIODevice::WriteOnly));
    srt.write("1\n00:00:00,000 --> 00:00:12,000\nHELLO\n");
    srt.close();
    QVERIFY(load(fixture("h264_aac.mp4"), 0, {{srt.fileName().toStdString(), "", "", true}}));
    engine->setPaused(true);
    engine->setRotation(90);
    const auto text = [this] {
      const QImage plain = picture(false), with = picture(true);
      QRect r;
      if (plain.size() != with.size() || with.size() != QSize(180, 320)) return r;
      for (int y = 0; y < with.height(); ++y) {
        for (int x = 0; x < with.width(); ++x) {
          if (with.pixel(x, y) != plain.pixel(x, y)) r |= QRect(x, y, 1, 1);
        }
      }
      return r;
    };
    QTRY_VERIFY(!text().isEmpty());
    QVERIFY(text().width() > text().height());
    QVERIFY(text().top() > 200);
  }

  void pictureSettingsBelongToOneVideo() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("multi_audio.mkv");
    QVERIFY(load(fixture("h264_aac.mp4")));
    engine->setRotation(270);
    engine->setBrightness(20);
    engine->setContrast(-15);
    engine->setDeinterlace(true);
    QTRY_COMPARE(mpvValue("video-rotate"), 270.0);
    QTRY_COMPARE(mpvValue("brightness"), 20.0);
    QTRY_COMPARE(mpvValue("contrast"), -15.0);
    QTRY_COMPARE(mpvText("deinterlace"), QByteArray("yes"));
    QVERIFY(load(fixture("multi_audio.mkv")));
    QTRY_COMPARE(mpvValue("video-rotate"), 0.0);
    QTRY_COMPARE(mpvValue("brightness"), 0.0);
    QTRY_COMPARE(mpvValue("contrast"), 0.0);
    QTRY_COMPARE(mpvText("deinterlace"), QByteArray("no"));
    const auto& s = engine->state();
    QVERIFY(s.rotation == 0 && s.brightness == 0 && s.contrast == 0 && !s.deinterlace);
  }

  // How different neighbouring rows are: high where two moments are mixed in one picture.
  static double combing(const QImage& image) {
    if (image.isNull()) return -1;
    double sum = 0;
    for (int y = 1; y + 1 < image.height(); ++y) {
      for (int x = 0; x < image.width(); ++x) {
        const int above = qGreen(image.pixel(x, y - 1)), here = qGreen(image.pixel(x, y)),
                  below = qGreen(image.pixel(x, y + 1));
        if ((here > above + 60 && here > below + 60) || (here < above - 60 && here < below - 60))
          ++sum;
      }
    }
    return sum;
  }

  void deinterlacing() {
    REQUIRE_FIXTURE("interlaced.mkv");
    QTemporaryDir dir;
    const double before = combing(pictureAt(fixture("interlaced.mkv"), 1));
    QVERIFY2(before > 100, qPrintable(QString::number(before)));
    QVERIFY(saveClip(dir.filePath("combed.mp4"), 1, 2));
    engine->setDeinterlace(true);
    QVERIFY(engine->state().deinterlace);
    QVERIFY(seekAndWait(1.5));
    QTRY_VERIFY2(combing(picture(false)) < before / 5,
                 qPrintable(QString::number(combing(picture(false)))));
    QVERIFY(saveClip(dir.filePath("smooth.mp4"), 1, 2));
    const double combed = combing(pictureAt(dir.filePath("combed.mp4"), 0.5));
    const double smooth = combing(pictureAt(dir.filePath("smooth.mp4"), 0.5));
    QVERIFY2(smooth < combed / 5, qPrintable(QStringLiteral("%1 %2").arg(smooth).arg(combed)));
  }

  // --- Where the sound goes
  // -----------------------------------------------------------------------

  void listsAudioDevices() {
    using Devices = std::vector<chobi::core::AudioDevice>;
    int answers = 0;
    connect(engine.get(), &PlayerEngine::audioDevicesListed, engine.get(),
            [&](const Devices& all, const std::string&) {
              ++answers;
              for (const auto& d : all) QVERIFY(!d.id.empty() && !d.name.empty() && d.id != "auto");
            });
    engine->requestAudioDevices();  // with nothing open
    QTRY_COMPARE_WITH_TIMEOUT(answers, 1, 10000);
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4")));
    engine->requestAudioDevices();
    QTRY_COMPARE_WITH_TIMEOUT(answers, 2, 10000);
  }

  void audioDeviceThatIsGone_data() {
    QTest::addColumn<bool>("fromTheStart");
    QTest::newRow("remembered") << true;
    QTest::newRow("chosen while playing") << false;
  }

  // The sound goes on elsewhere, and Chobi says so once.
  void audioDeviceThatIsGone() {
    QFETCH(bool, fromTheStart);
    REQUIRE_FIXTURE("h264_aac.mp4");
#ifdef Q_OS_WIN
    const std::string gone = "wasapi/{00000000-0000-0000-0000-000000000000}";
    const char* const system = "wasapi";
#else
    const std::string gone = "alsa/no-such-device";
    const char* const system = "alsa";
    QTemporaryDir dir;  // a sound system with one device, which swallows everything
    QFile config(dir.filePath("asound.conf"));
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write("pcm.default { type null }\n");
    config.close();
    qputenv("ALSA_CONFIG_PATH", config.fileName().toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("ALSA_CONFIG_PATH"); });
#endif
    if (fromTheStart) {
      engine.reset();
      MpvEngine::Options o;
      o.headless = true;
      o.initialAudioDevice = gone;
      engine = std::make_unique<MpvEngine>(o);
      QCOMPARE(engine->state().audioDevice, gone);
    }
    mpv_set_property_string(engine->handle(), "ao", system);
    mpv_set_property_string(engine->handle(), "mute", "yes");  // a real one may play it
    QSignalSpy warned(engine.get(), &PlayerEngine::warningRaised);
    QSignalSpy changed(engine.get(), &PlayerEngine::audioDeviceChanged);
    QVERIFY(load(fixture("h264_aac.mp4")));
    if (!fromTheStart) {
      QTRY_VERIFY(engine->state().position > 0.2);
      QCOMPARE(warned.count(), 0);
#ifdef Q_OS_WIN
      if (mpvText("current-ao") != system) QSKIP("this machine has no sound");
#endif
      QCOMPARE(mpvText("current-ao"), QByteArray(system));
      engine->setAudioDevice(gone);
      engine->seekAbsolute(0, true);  // ALSA's "null" has swallowed all the sound by now
    }
    QTRY_VERIFY_WITH_TIMEOUT(warned.count() == 1, 10000);
    QCOMPARE(engine->state().audioDevice, std::string());
    QCOMPARE(changed.count(), fromTheStart ? 1 : 2);
    QTRY_COMPARE(mpvText("audio-device"), QByteArray("auto"));
#ifndef Q_OS_WIN  // a test machine there may have no sound at all
    QTest::qWait(300);
    QVERIFY(selectedOf(engine->tracks(), TrackType::Audio) != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(mpvText("current-ao"), QByteArray("alsa"), 5000);
#endif
    const double from = engine->state().position;
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > from + 0.5, 5000);
    QCOMPARE(warned.count(), 1);
  }

  void manualSubtitleWithLegacyEncoding() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4")));
    engine->addSubtitleFile(fixture("cp1252.srt").toStdString(), true, "cp1252.srt", "");
    QTRY_VERIFY_WITH_TIMEOUT(selectedOf(engine->tracks(), TrackType::Subtitle) != nullptr, 5000);
  }

  // A "video" that is really a playlist must not make Chobi contact the server it names.
  void aVideoFileCannotOpenOtherPlaces_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("connects");
    QTest::newRow("posing as a video") << "Film.mkv" << false;
    QTest::newRow("capitals") << "FILM.MP4" << false;
    QTest::newRow("an honest playlist") << "list.m3u" << true;
  }
  void aVideoFileCannotOpenOtherPlaces() {
    QFETCH(QString, name);
    QFETCH(bool, connects);
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QSignalSpy asked(&server, &QTcpServer::newConnection);
    QTemporaryDir dir;
    QFile f(dir.filePath(name));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("#EXTM3U\nhttp://127.0.0.1:" + QByteArray::number(server.serverPort()) + "/a.mp4\n");
    f.close();
    QSignalSpy failed(engine.get(), &PlayerEngine::fileFailed);
    engine->open(f.fileName().toStdString(), 0, {});
    if (connects) {
      QTRY_VERIFY_WITH_TIMEOUT(!asked.isEmpty(), 5000);
    } else {
      QTRY_VERIFY_WITH_TIMEOUT(!failed.isEmpty(), 5000);
      QTest::qWait(200);
      QVERIFY(asked.isEmpty());
    }
  }

  void subtitlesMayStillNeedASecondFile() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4")));  // .idx + .sub
    const auto allowed = [this] {
      int v = -1;
      mpv_get_property(engine->handle(), "access-references", MPV_FORMAT_FLAG, &v);
      return v;
    };
    QTRY_COMPARE(allowed(), 1);
  }

  void mpvRunsNoScriptsOfItsOwn() {
    for (const char* name : {"load-stats-overlay", "load-console", "load-select",
                             "load-positioning", "load-commands", "load-context-menu"}) {
      char* value = mpv_get_property_string(engine->handle(), name);
      if (value) QCOMPARE(value, "no");  // null: this mpv doesn't have it
      mpv_free(value);
    }
  }

  void brokenInputsFailGracefully_data() {
    QTest::addColumn<QString>("file");
    QTest::newRow("random bytes") << "garbage.mkv";
    QTest::newRow("empty file") << "empty.mp4";
    QTest::newRow("mp4 without moov") << "truncated.mp4";
    QTest::newRow("missing file") << "no-such-file.mkv";
  }

  void brokenInputsFailGracefully() {
    QFETCH(QString, file);
    QString error;
    QVERIFY(!load(fixture(file), 0, {}, &error));
    QVERIFY2(!error.isEmpty(), "expected a user-facing error message");
    qInfo("%s -> %s", qPrintable(file), qPrintable(error.section('\n', 0, 0)));
    // The engine must still be usable afterwards.
    REQUIRE_FIXTURE("h264_aac.mp4");
    QVERIFY(load(fixture("h264_aac.mp4")));
  }

  // Files opened in quick succession: what becomes of the replaced ones is not reported any more.
  void replacedFilesReportNothing() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("garbage.mkv");
    const std::string good = fixture("h264_aac.mp4").toStdString();
    const std::string bad = fixture("garbage.mkv").toStdString();
    for (int ms = 0; ms <= 24; ms += 2) {
      engine->open(bad, 0, {});
      QTest::qWait(ms);
      engine->open(bad, 0, {});
      engine->open(good, 0, {});
      QSignalSpy failed(engine.get(), &PlayerEngine::fileFailed);
      QSignalSpy loaded(engine.get(), &PlayerEngine::fileLoaded);
      QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 15000);
      QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0, 15000);
      QCOMPARE(failed.size(), 0);
      QCOMPARE(loaded.size(), 1);
      QCOMPARE(engine->state().mediaTitle, std::string("h264_aac.mp4"));
    }
  }

  void partialDownloadPlays() {
    REQUIRE_FIXTURE("truncated.mkv");
    QVERIFY(load(fixture("truncated.mkv")));
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0.5, 8000);
  }

  void initialVolumeAppliesAndSurvivesFileSwitches() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("multi_audio.mkv");
    engine.reset();
    MpvEngine::Options o;
    o.headless = true;
    o.initialVolume = 86;  // the remembered volume from the last session
    engine = std::make_unique<MpvEngine>(o);
    QCOMPARE(engine->state().volume, 86.0);
    QVERIFY(load(fixture("h264_aac.mp4")));
    QTest::qWait(200);
    QCOMPARE(engine->state().volume, 86.0);  // mpv agrees after loading
    engine->setVolume(55);
    QVERIFY(load(fixture("multi_audio.mkv")));
    QTest::qWait(200);
    QCOMPARE(engine->state().volume, 55.0);  // kept when switching videos
  }

  void nightModeEvensOutQuietAndLoud_data() {
    QTest::addColumn<QString>("file");
    QTest::newRow("stereo") << "quiet_loud.mkv";
    QTest::newRow("5.1") << "quiet_loud_51.mkv";
    QTest::newRow("5.1 through stereo speakers") << "quiet_loud_51.mkv";
  }

  void nightModeEvensOutQuietAndLoud() {
    QFETCH(QString, file);
    REQUIRE_FIXTURE(file);
    if (qstrcmp(QTest::currentDataTag(), "5.1 through stereo speakers") == 0) {
      mpv_set_property_string(engine->handle(), "audio-channels", "stereo");
    }
    const auto measure = [&](bool night, double boost) {
      engine->setNightMode(night);
      engine->setVolumeBoost(boost);
      std::vector<Level> all = levels(fixture(file));
      if (all.size() < 14) {
        qWarning("only %d s of sound", static_cast<int>(all.size()));
        all.resize(15);
      }
      double peak = -200;
      for (const Level& l : all) peak = std::max(peak, l.peak);
      // quiet and loud after they have settled, quiet again right after the loud part
      const std::array<double, 4> r{all[3].rms, all[8].rms, all[11].rms, peak};
      qInfo("night %d, boost %+3.0f dB: quiet %.1f, loud %.1f, quiet again %.1f, peak %.1f dBFS",
            night, boost, r[0], r[1], r[2], r[3]);
      return r;
    };
    const auto plain = measure(false, 0);
    const auto boosted = measure(false, 6);
    const auto night = measure(true, 0);
    const auto both = measure(true, 12);
    QVERIFY(engine->state().nightMode);

    QVERIFY(plain[1] - plain[0] > 20);
    QVERIFY(std::fabs(boosted[0] - plain[0] - 6) < 0.3);
    QVERIFY(night[0] > plain[0] + 8);         // quiet: clearly louder
    QVERIFY(night[1] < plain[1] - 3);         // loud: quieter
    QVERIFY(night[1] - night[0] < 12);        // and close together
    QVERIFY(night[2] > plain[2] + 8);         // also soon after the loud part
    QVERIFY(both[0] > night[0] + 7);          // the boost still helps
    QVERIFY(night[3] < -1 && both[3] < -1);   // and nothing clips
  }

  void nightModeSwitchesWithoutInterrupting_data() {
    QTest::addColumn<int>("track");
    QTest::addColumn<double>("speed");
    QTest::newRow("stereo") << 1 << 1.0;
    QTest::newRow("5.1") << 2 << 1.0;
    QTest::newRow("mono, faster") << 3 << 1.5;
  }

  void nightModeSwitchesWithoutInterrupting() {
    QFETCH(int, track);
    QFETCH(double, speed);
    REQUIRE_FIXTURE("multi_audio.mkv");
    QVERIFY(load(fixture("multi_audio.mkv")));
    engine->selectAudioTrack(track);
    engine->setSpeed(speed);
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 1.0, 8000);
    QSignalSpy restarted(engine.get(), &PlayerEngine::playbackRestarted);
    QSignalSpy moved(engine.get(), &PlayerEngine::positionChanged);
    QSignalSpy warned(engine.get(), &PlayerEngine::warningRaised);
    double drift = 0;
    for (int i = 0; i < 4; ++i) {
      engine->setNightMode(i % 2 == 0);
      const double before = engine->state().position;
      QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > before + 0.6, 8000);
      QCOMPARE(mpvText("af").contains("acompressor"), i % 2 == 0);
      drift = std::max(drift, std::fabs(mpvValue("avsync")));
    }
    qInfo("largest A/V difference: %.1f ms", drift * 1000);
    QVERIFY(restarted.isEmpty());  // no seek, no restart
    QVERIFY(warned.isEmpty());
    double last = 0;
    for (const auto& m : moved) {
      QVERIFY(m.first().toDouble() >= last);
      last = m.first().toDouble();
    }
    QCOMPARE(mpvValue("speed"), speed);
    const Track* sel = selectedOf(engine->tracks(), TrackType::Audio);
    QVERIFY(sel && sel->id == track);
  }

  void nightModeAndBoostCarryOver() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("hevc.mkv");
    REQUIRE_FIXTURE("multi_audio.mkv");
    engine->setNightMode(true);
    engine->setVolumeBoost(12);
    for (const char* file : {"h264_aac.mp4", "hevc.mkv" /* no sound */, "multi_audio.mkv"}) {
      QVERIFY(load(fixture(file)));
      QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > 0.3, 8000);
      QVERIFY(mpvText("af").contains("acompressor"));
      QCOMPARE(mpvValue("volume-gain"), 12.0);
    }
    QVERIFY(engine->state().nightMode);
    QVERIFY(selectedOf(engine->tracks(), TrackType::Audio));
    // The most Chobi asks for is what mpv allows unless told otherwise, since 0.38.
    QCOMPARE(mpvValue("volume-gain-max"), 12.0);
    engine->setNightMode(false);
    QTRY_VERIFY(mpvText("af").isEmpty());
  }

  // An FFmpeg can be built without some of its filters.
  void nightModeWithoutItsFilterKeepsTheSound_data() {
    QTest::addColumn<QByteArray>("filter");
    QTest::addColumn<bool>("playing");
    QTest::newRow("missing, before the first file") << QByteArray("nosuchfilter=a=1") << false;
    QTest::newRow("missing, while playing") << QByteArray("nosuchfilter=a=1") << true;
    QTest::newRow("one of two missing") << QByteArray("volume=volume=1,nosuchfilter=a=1") << true;
    QTest::newRow("breaks on this sound") << QByteArray("channelmap=map=9") << true;
    QTest::newRow("breaks on the first sound") << QByteArray("channelmap=map=9") << false;
  }

  void nightModeWithoutItsFilterKeepsTheSound() {
    QFETCH(QByteArray, filter);
    QFETCH(bool, playing);
    REQUIRE_FIXTURE("h264_aac.mp4");
    engine.reset();
    MpvEngine::Options o;
    o.headless = true;
    o.nightModeFilter = filter;
    engine = std::make_unique<MpvEngine>(o);
    QSignalSpy warned(engine.get(), &PlayerEngine::warningRaised);
    QSignalSpy changed(engine.get(), &PlayerEngine::nightModeChanged);
    const auto play = [&] {
      return load(fixture("h264_aac.mp4")) &&
             QTest::qWaitFor([&] { return engine->state().position > 0.5; }, 8000);
    };
    if (playing) QVERIFY(play());
    engine->setNightMode(true);
    if (!playing) QVERIFY(play());
    QTRY_COMPARE_WITH_TIMEOUT(warned.size(), 1, 5000);
    QVERIFY(!engine->state().nightMode);
    QCOMPARE(changed.size(), 2);  // on, and off again
    QTRY_VERIFY(mpvText("af").isEmpty());
    QVERIFY(selectedOf(engine->tracks(), TrackType::Audio));
    const double before = engine->state().position;
    QTRY_VERIFY_WITH_TIMEOUT(engine->state().position > before + 0.5, 5000);
    QVERIFY(mpvValue("audio-params/samplerate") > 0);  // sound is still being played
    QVERIFY(play());  // and in the next file
    QVERIFY(selectedOf(engine->tracks(), TrackType::Audio));
    QCOMPARE(warned.size(), 1);
  }

  void repeatedFileSwitchingIsStable() {
    REQUIRE_FIXTURE("h264_aac.mp4");
    REQUIRE_FIXTURE("multi_audio.mkv");
    auto switchFiles = [this](int count) {
      for (int i = 0; i < count; ++i) {
        if (!load(fixture(i % 2 ? "multi_audio.mkv" : "h264_aac.mp4"))) return false;
      }
      return true;
    };
    QVERIFY(switchFiles(10));  // warm-up: caches, decoder pools
    const long before = residentKb();
    QVERIFY(switchFiles(100));
    const long after = residentKb();
    if (before > 0) {
      qInfo("RSS across 100 file switches: %ld kB -> %ld kB (%+ld kB)", before, after,
            after - before);
    }
  }

 private:
  static long residentKb() {  // Linux only; other platforms report -1
    QFile status(QStringLiteral("/proc/self/status"));
    if (!status.open(QIODevice::ReadOnly)) return -1;
    for (const QByteArray& line : status.readAll().split('\n')) {
      if (line.startsWith("VmRSS:")) return line.mid(6).trimmed().split(' ').first().toLong();
    }
    return -1;
  }
};

QTEST_GUILESS_MAIN(MpvEngineTest)
#include "test_mpv_engine.moc"
