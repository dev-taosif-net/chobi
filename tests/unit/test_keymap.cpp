// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/KeyMap.h"

using namespace chobi::core;

Q_DECLARE_METATYPE(chobi::core::Key)
Q_DECLARE_METATYPE(chobi::core::Action)

class KeyMapTest : public QObject {
  Q_OBJECT

 private slots:
  void specTable_data() {
    QTest::addColumn<Key>("key");
    QTest::addColumn<bool>("ctrl");
    QTest::addColumn<Action>("expected");
    QTest::newRow("Right") << Key::Right << false << Action::SeekForward;
    QTest::newRow("Left") << Key::Left << false << Action::SeekBackward;
    QTest::newRow("Up") << Key::Up << false << Action::VolumeUp;
    QTest::newRow("Down") << Key::Down << false << Action::VolumeDown;
    QTest::newRow("Space") << Key::Space << false << Action::TogglePause;
    QTest::newRow("Esc") << Key::Escape << false << Action::Quit;
    QTest::newRow("Backspace") << Key::Backspace << false << Action::PauseAndMinimize;
    QTest::newRow("F") << Key::F << false << Action::ToggleFullscreen;
    QTest::newRow("Enter") << Key::Enter << false << Action::ToggleFullscreen;
    QTest::newRow("M") << Key::M << false << Action::ToggleMute;
    QTest::newRow("S") << Key::S << false << Action::ToggleSubtitles;
    QTest::newRow("Z") << Key::Z << false << Action::SubtitlesEarlier;
    QTest::newRow("X") << Key::X << false << Action::SubtitlesLater;
    QTest::newRow("+") << Key::Plus << false << Action::SubtitlesBigger;
    QTest::newRow("-") << Key::Minus << false << Action::SubtitlesSmaller;
    QTest::newRow("Ctrl++") << Key::Plus << true << Action::None;
    QTest::newRow("Ctrl+Z") << Key::Z << true << Action::None;
    QTest::newRow("A") << Key::A << false << Action::CycleAudioTrack;
    QTest::newRow("O") << Key::O << false << Action::OpenFile;
    QTest::newRow("N") << Key::N << false << Action::NextFile;
    QTest::newRow("PageDown") << Key::PageDown << false << Action::NextFile;
    QTest::newRow("P") << Key::P << false << Action::PreviousFile;
    QTest::newRow("PageUp") << Key::PageUp << false << Action::PreviousFile;
    QTest::newRow("Ctrl+Right") << Key::Right << true << Action::NextChapter;
    QTest::newRow("Ctrl+Left") << Key::Left << true << Action::PreviousChapter;
    QTest::newRow("L") << Key::L << false << Action::LoopSection;
    QTest::newRow("[") << Key::BracketLeft << false << Action::Slower;
    QTest::newRow("]") << Key::BracketRight << false << Action::Faster;
    QTest::newRow("\\") << Key::Backslash << false << Action::NormalSpeed;
    QTest::newRow(".") << Key::Period << false << Action::NextFrame;
    QTest::newRow(",") << Key::Comma << false << Action::PreviousFrame;
    QTest::newRow("J") << Key::J << false << Action::AudioEarlier;
    QTest::newRow("K") << Key::K << false << Action::AudioLater;
    QTest::newRow("Ctrl+J") << Key::J << true << Action::None;
    QTest::newRow("D") << Key::D << false << Action::ToggleNightMode;
    QTest::newRow("W") << Key::W << false << Action::ToggleFillScreen;
    QTest::newRow("C") << Key::C << false << Action::TakeScreenshot;
    QTest::newRow("V") << Key::V << false << Action::SaveClip;
    QTest::newRow("Ctrl+V") << Key::V << true << Action::None;
    QTest::newRow("T") << Key::T << false << Action::ToggleAlwaysOnTop;
    QTest::newRow("I") << Key::I << false << Action::ToggleMiniPlayer;
    QTest::newRow("Ctrl+O") << Key::O << true << Action::OpenFile;
    QTest::newRow("Ctrl+Q") << Key::Q << true << Action::Quit;
  }

  void specTable() {
    QFETCH(Key, key);
    QFETCH(bool, ctrl);
    QFETCH(Action, expected);
    KeyModifiers m;
    m.ctrl = ctrl;
    QCOMPARE(actionForKey(key, m), expected);
  }

  void mediaKeys() {
    QCOMPARE(actionForKey(Key::MediaPlayPause, {}), Action::TogglePause);
    QCOMPARE(actionForKey(Key::MediaPause, {}), Action::Pause);
    QCOMPARE(actionForKey(Key::MediaStop, {}), Action::Stop);
    QCOMPARE(actionForKey(Key::MediaNext, {}), Action::NextFile);
    QCOMPARE(actionForKey(Key::MediaPrevious, {}), Action::PreviousFile);
    for (Key key : {Key::MediaPlayPause, Key::MediaPause, Key::MediaStop, Key::MediaNext,
                    Key::MediaPrevious}) {
      QVERIFY(isMediaKey(key));
    }
    for (Key key : {Key::Unknown, Key::Space, Key::N, Key::P}) QVERIFY(!isMediaKey(key));
  }

  void backspaceNeverQuits() {
    for (bool ctrl : {false, true}) {
      for (bool shift : {false, true}) {
        KeyModifiers m{ctrl, shift, false, false};
        QVERIFY(actionForKey(Key::Backspace, m) != Action::Quit);
      }
    }
  }

  void plainQDoesNothing() { QCOMPARE(actionForKey(Key::Q, {}), Action::None); }

  void shiftOnlyMattersForTypingPlusAndMinus() {
    const KeyModifiers shift{false, true, false, false};
    QCOMPARE(actionForKey(Key::Plus, shift), Action::SubtitlesBigger);  // US layout: Shift+=
    QCOMPARE(actionForKey(Key::Minus, shift), Action::SubtitlesSmaller);
    QCOMPARE(actionForKey(Key::Plus, {false, true, true, false}), Action::None);  // Alt+Shift
    QCOMPARE(actionForKey(Key::Z, shift), Action::None);
    QCOMPARE(actionForKey(Key::X, shift), Action::None);
  }

  void unlistedModifiersDoNothing() {
    QCOMPARE(actionForKey(Key::F, {false, true, false, false}), Action::None);   // Shift+F
    QCOMPARE(actionForKey(Key::Left, {false, false, true, false}), Action::None);  // Alt+Left
    QCOMPARE(actionForKey(Key::Right, {true, true, false, false}), Action::None);  // Ctrl+Shift+Right
    QCOMPARE(actionForKey(Key::C, {true, false, false, false}), Action::None);     // Ctrl+C
    QCOMPARE(actionForKey(Key::O, {true, true, false, false}), Action::None);  // Ctrl+Shift+O
    QCOMPARE(actionForKey(Key::Unknown, {}), Action::None);
  }
};

QTEST_APPLESS_MAIN(KeyMapTest)
#include "test_keymap.moc"
