// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/AudioDevice.h"

using chobi::core::AudioDevice;
using chobi::core::devicesToOffer;
using Devices = std::vector<AudioDevice>;

class AudioDeviceTest : public QObject {
  Q_OBJECT

  const Devices all = {{"", "Autoselect device"},         {"pipewire", "Default (pipewire)"},
                       {"pipewire/speakers", "Speakers"}, {"pipewire/headset", "Headset"},
                       {"alsa", "Default (alsa)"},        {"alsa/hw:0", "Card 0"}};

 private slots:
  void onlyThoseOfTheSystemInUse() {
    QCOMPARE(devicesToOffer(all, "pipewire", ""),
             Devices({{"pipewire/speakers", "Speakers"}, {"pipewire/headset", "Headset"}}));
    QCOMPARE(devicesToOffer(all, "alsa", ""), Devices({{"alsa/hw:0", "Card 0"}}));
  }

  void withoutSoundTheFirstSystemCounts() {
    QCOMPARE(devicesToOffer(all, "", "").size(), std::size_t{2});
    QCOMPARE(devicesToOffer(all, "null", "").front().id, std::string("pipewire/speakers"));
  }

  void theChosenOneStaysInTheList() {
    QCOMPARE(devicesToOffer(all, "pipewire", "alsa/hw:0").back().name, std::string("Card 0"));
    const Devices unplugged = devicesToOffer(all, "pipewire", "pipewire/usb");
    QCOMPARE(unplugged.size(), std::size_t{3});
    QCOMPARE(unplugged.back().id, std::string("pipewire/usb"));
    QCOMPARE(devicesToOffer(all, "pipewire", "pipewire/headset").size(), std::size_t{2});
  }

  void nothingToOffer() {
    QVERIFY(devicesToOffer({}, "", "").empty());
    QVERIFY(devicesToOffer({{"", "Autoselect device"}, {"alsa", "Default"}}, "alsa", "").empty());
    QCOMPARE(devicesToOffer({}, "", "x/y").size(), std::size_t{1});
  }
};

QTEST_APPLESS_MAIN(AudioDeviceTest)
#include "test_audio_device.moc"
