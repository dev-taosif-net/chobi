// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/MiniPlayer.h"

using namespace chobi::core;

class MiniPlayerTest : public QObject {
  Q_OBJECT

  static bool inside(const Box& b, const Box& area) {
    return b.x >= area.x && b.y >= area.y && b.x + b.width <= area.x + area.width &&
           b.y + b.height <= area.y + area.height;
  }
  static double shape(const Box& b) { return double(b.width) / b.height; }

 private slots:
  void opensInTheCornerWithTheVideosShape() {
    // A second monitor left of the first one, with a taskbar at its bottom.
    const Box area{-1920, 100, 1920, 1040};
    for (double aspect : {16.0 / 9, 4.0 / 3, 2.39, 1.0, 9.0 / 16}) {
      const Box b = miniPlayerPlace(area, aspect);
      QVERIFY(qAbs(shape(b) - aspect) < 0.02);
      QCOMPARE(b.x + b.width, -16);
      QCOMPARE(b.y + b.height, 1140 - 16);
      QVERIFY(qAbs(b.width * b.height - 480 * 270) < 1000);  // as large for every shape
    }
    const Box unknown = miniPlayerPlace(area, 0);
    QCOMPARE(unknown.width, 480);
    QCOMPARE(unknown.height, 270);
  }

  void fitsAnyScreenAndShape() {
    for (const Box& area : {Box{0, 0, 1366, 728}, Box{0, 0, 800, 600}, Box{0, 24, 720, 1200},
                            Box{0, 0, 3840, 2100}, Box{0, 0, 200, 100}}) {
      for (double aspect : {0.0, 0.01, 0.5625, 1.78, 2.76, 100.0, -1.0}) {
        const Box b = miniPlayerPlace(area, aspect);
        QVERIFY(inside(b, area));
        if (area.width > 200) QVERIFY(b.width >= kMiniMinWidth && b.height >= kMiniMinHeight);
      }
    }
  }

  void anotherShapeKeepsSizeAndCorner() {
    const Box area{0, 0, 1920, 1040};
    const Box corner{1424, 754, 480, 270};
    const Box tall = miniPlayerReshaped(corner, area, 9.0 / 16);
    QCOMPARE(tall.x + tall.width, 1904);
    QCOMPARE(tall.y + tall.height, 1024);
    QVERIFY(qAbs(tall.width * tall.height - 480 * 270) < 1000);
    // Moved to the top left and made larger by the user.
    const Box own{10, 20, 800, 450};
    const Box square = miniPlayerReshaped(own, area, 1);
    QCOMPARE(square.x, 10);
    QCOMPARE(square.y, 20);
    QVERIFY(square.width >= 598 && square.width <= 602);
    // Partly outside the screen: comes back.
    QVERIFY(inside(miniPlayerReshaped({1800, 900, 480, 270}, area, 1.5), area));
  }

  void movedIntoOnlyMovesWhatSticksOut() {
    const Box area{0, 0, 1000, 800};
    const Box fine = movedInto({10, 20, 300, 200}, area);
    QCOMPARE(fine.x, 10);
    QCOMPARE(fine.width, 300);
    const Box gone = movedInto({5000, -300, 3000, 200}, area);
    QVERIFY(inside(gone, area));
    QCOMPARE(gone.height, 200);
  }
};

QTEST_APPLESS_MAIN(MiniPlayerTest)
#include "test_mini_player.moc"
