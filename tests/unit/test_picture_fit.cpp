// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include "core/PictureFit.h"

using chobi::core::PictureFit;
using chobi::core::standInScale;

class PictureFitTest : public QObject {
  Q_OBJECT

  static bool near(double a, double b) { return qAbs(a - b) < 1e-6; }

 private slots:
  void fittedPictureScalesWithItself() {
    // The film's width decides at both sizes, then its height at the smaller one.
    QVERIFY(near(standInScale({2.4}, 1920, 1080, 960, 700), 0.5));
    QVERIFY(near(standInScale({2.4}, 1920, 1080, 960, 200), 480.0 / 1920));
    QVERIFY(near(standInScale({}, 1920, 1080, 960, 540), 0.5));  // nothing known yet
    QVERIFY(near(standInScale({2.4}, 0, 0, 960, 540), 1));
  }

  void filledPictureStaysFilled() {
    // Same shape of window: exact.
    QVERIFY(near(standInScale({2.4, true}, 1920, 1080, 960, 540), 0.5));
    // The left and right edges were cut off; the wider window needs them. No black instead.
    const double wide = standInScale({2.4, true}, 1920, 1080, 960, 400);
    QVERIFY(near(wide, 0.5));
    QVERIFY(1080 * wide >= 400);
    const double tall = standInScale({1.5, true}, 1920, 1080, 600, 600);
    QVERIFY(1920 * tall >= 600 && 1080 * tall >= 600 - 1e-6);
  }

  void zoomedPicture() {
    QVERIFY(near(standInScale({2.4, false, 1.1}, 1920, 1080, 960, 540), 0.5));
    // Cut off above and below in the wide window, not in the square one.
    const double square = standInScale({16.0 / 9, false, 1.5}, 1920, 1080, 800, 800);
    QVERIFY(near(1080 * square, 675));  // 800 / (16/9) * 1.5
  }
};

QTEST_APPLESS_MAIN(PictureFitTest)
#include "test_picture_fit.moc"
