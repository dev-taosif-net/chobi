// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include <memory>

#include "app/SeekSlider.h"

using chobi::SeekSlider;

class TestSeekSlider : public QObject {
  Q_OBJECT

  std::unique_ptr<SeekSlider> slider;

  void mouse(QEvent::Type type, QPoint p, Qt::MouseButton button, Qt::MouseButtons buttons) {
    QMouseEvent e(type, p, slider->mapToGlobal(p), button, buttons, Qt::NoModifier);
    QApplication::sendEvent(slider.get(), &e);
  }

 private slots:
  void init() {
    slider = std::make_unique<SeekSlider>();
    slider->resize(600, 24);
    slider->setDuration(6000);
    slider->setPosition(100);
    slider->show();
    QVERIFY(QTest::qWaitForWindowExposed(slider.get()));
  }

  void clickSeeksExactlyOnce() {
    QSignalSpy spy(slider.get(), &SeekSlider::seekRequested);
    const QPoint p(400, 12);
    mouse(QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, p + QPoint(2, 0), Qt::NoButton, Qt::LeftButton);  // hand jitter
    mouse(QEvent::MouseButtonRelease, p + QPoint(2, 0), Qt::LeftButton, Qt::NoButton);
    QCOMPARE(spy.count(), 1);
    QVERIFY(spy.at(0).at(1).toBool());  // exact
  }

  void dragScrubsByKeyframeLikeMpv() {
    QSignalSpy spy(slider.get(), &SeekSlider::seekRequested);
    mouse(QEvent::MouseButtonPress, QPoint(300, 12), Qt::LeftButton, Qt::LeftButton);
    for (int x = 310; x <= 400; x += 10) {
      mouse(QEvent::MouseMove, QPoint(x, 12), Qt::NoButton, Qt::LeftButton);
    }
    mouse(QEvent::MouseButtonRelease, QPoint(400, 12), Qt::LeftButton, Qt::NoButton);
    QVERIFY(spy.count() >= 3);
    QVERIFY(spy.first().at(1).toBool());  // press: exact
    QVERIFY(!spy.at(1).at(1).toBool());   // moves: keyframe
    QVERIFY(!spy.last().at(1).toBool());  // release adds nothing: the last keyframe seek stands...
    QCOMPARE(spy.last().at(0).toDouble(), slider->value() / 1000.0);  // ...at the drop point
  }

  void hoverTellsWhatAClickThereSeeksTo() {
    QSignalSpy hovered(slider.get(), &SeekSlider::hovered);
    QSignalSpy seeks(slider.get(), &SeekSlider::seekRequested);
    // Fractions of a pixel too: that is what a mouse reports at 125 % scaling.
    for (double x = 0; x < 600; x += 7.3) {
      slider->setPosition(100);
      const QPointF p(x, 12);
      hovered.clear();
      seeks.clear();
      QMouseEvent move(QEvent::MouseMove, p, slider->mapToGlobal(p), Qt::NoButton, Qt::NoButton,
                       Qt::NoModifier);
      QApplication::sendEvent(slider.get(), &move);
      QCOMPARE(hovered.count(), 1);
      QVERIFY(seeks.isEmpty());
      QMouseEvent press(QEvent::MouseButtonPress, p, slider->mapToGlobal(p), Qt::LeftButton,
                        Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(slider.get(), &press);
      mouse(QEvent::MouseButtonRelease, p.toPoint(), Qt::LeftButton, Qt::NoButton);
      // A click on the handle doesn't seek: playback stays where it is.
      const double after = seeks.isEmpty() ? 100.0 : seeks.at(0).at(0).toDouble();
      QCOMPARE(hovered.at(0).at(0).toDouble(), after);
    }
  }

  void hoverFollowsADragEvenOutsideTheBar() {
    QSignalSpy hovered(slider.get(), &SeekSlider::hovered);
    QSignalSpy ended(slider.get(), &SeekSlider::hoverEnded);
    QSignalSpy seeks(slider.get(), &SeekSlider::seekRequested);
    mouse(QEvent::MouseButtonPress, QPoint(300, 12), Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, QPoint(400, -80), Qt::NoButton, Qt::LeftButton);
    QCOMPARE(hovered.last().at(0).toDouble(), seeks.last().at(0).toDouble());
    QCOMPARE(hovered.last().at(1).toInt(), 400);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(slider.get(), &leave);
    QVERIFY(ended.isEmpty());
    mouse(QEvent::MouseMove, QPoint(900, -80), Qt::NoButton, Qt::LeftButton);
    QCOMPARE(hovered.last().at(0).toDouble(), 6000.0);
    QCOMPARE(hovered.last().at(1).toInt(), 599);
    mouse(QEvent::MouseButtonRelease, QPoint(900, -80), Qt::LeftButton, Qt::NoButton);
    QCOMPARE(ended.count(), 1);
  }

  void hoverEndsWithTheMouseOrTheDuration() {
    QSignalSpy hovered(slider.get(), &SeekSlider::hovered);
    QSignalSpy ended(slider.get(), &SeekSlider::hoverEnded);
    const auto hover = [&] {
      hovered.clear();
      ended.clear();
      mouse(QEvent::MouseMove, QPoint(400, 12), Qt::NoButton, Qt::NoButton);
      return hovered.count() == 1 && ended.isEmpty();
    };
    QVERIFY(hover());
    const double before = hovered.at(0).at(0).toDouble();
    slider->setPosition(200);  // playback goes on under a still mouse
    QCOMPARE(hovered.count(), 1);
    slider->setDuration(12000);  // the same place is another time now
    QCOMPARE(hovered.count(), 2);
    QVERIFY(qAbs(hovered.at(1).at(0).toDouble() - 2 * before) < 0.01);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(slider.get(), &leave);
    QCOMPARE(ended.count(), 1);
    slider->setDuration(6000);
    QCOMPARE(hovered.count(), 2);

    QVERIFY(hover());
    slider->resize(500, 24);
    QCOMPARE(ended.count(), 1);
    QVERIFY(hover());
    slider->hide();
    QCOMPARE(ended.count(), 1);
    slider->show();
    QVERIFY(hover());
    slider->setDuration(0);
    QCOMPARE(ended.count(), 1);
    QCOMPARE(hovered.count(), 1);
    QVERIFY(!hover());  // nothing to seek in
  }
};

QTEST_MAIN(TestSeekSlider)
#include "test_seek_slider.moc"
