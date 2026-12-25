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

  void marksAreWhereAClickGoesToTheChapter() {
    slider->setChapters(
        {{0, "a"}, {1234.5678, "b"}, {3000, "c"}, {3001, "d"}, {5990, "e"}, {7000, "f"}});
    const std::vector<int> marks = slider->chapterMarks();
    // Not at 0, not two on top of each other, not beyond the end.
    QCOMPARE(marks.size(), std::size_t{3});
    QSignalSpy hovered(slider.get(), &SeekSlider::hovered);
    QSignalSpy seeks(slider.get(), &SeekSlider::seekRequested);
    const auto clickOn = [&](int x) {
      hovered.clear();
      seeks.clear();
      mouse(QEvent::MouseMove, QPoint(x, 12), Qt::NoButton, Qt::NoButton);
      mouse(QEvent::MouseButtonPress, QPoint(x, 12), Qt::LeftButton, Qt::LeftButton);
      mouse(QEvent::MouseButtonRelease, QPoint(x, 12), Qt::LeftButton, Qt::NoButton);
      return seeks.isEmpty() ? -1 : seeks.first().first().toDouble();
    };
    const double starts[] = {1234.567, 3000, 5990};
    for (std::size_t i = 0; i < 3; ++i) {
      QCOMPARE(slider->xFor(starts[i]), marks[i]);
      QCOMPARE(clickOn(marks[i]), starts[i]);
      QCOMPARE(hovered.first().first().toDouble(), starts[i]);
      const double before = clickOn(marks[i] - 20), after = clickOn(marks[i] + (i < 2 ? 20 : 1));
      QVERIFY(before < starts[i] && after > starts[i]);
      slider->setPosition(100);  // the handle out of the way again
    }
    slider->setChapters({});
    QVERIFY(slider->chapterMarks().empty());
  }

  void marksStayApartHoweverManyChapters() {
    std::vector<chobi::core::Chapter> many;
    for (int i = 0; i < 3000; ++i) many.push_back({i * 2.0, ""});
    slider->setChapters(many);
    const std::vector<int> marks = slider->chapterMarks();
    QVERIFY(marks.size() > 50);
    for (std::size_t i = 1; i < marks.size(); ++i) QVERIFY(marks[i] - marks[i - 1] >= 8);
    QVERIFY(marks.back() < slider->width());
    slider->setDuration(0);
    QVERIFY(slider->chapterMarks().empty());
  }

  void paintsMarksAndTheSection() {
    slider->setPosition(3000);
    const auto brighter = [&](const QImage& before, int x, int y) {
      const QImage now = slider->grab().toImage();
      return qGray(now.pixel(x, y)) != qGray(before.pixel(x, y));
    };
    const int middle = slider->height() / 2;
    const QImage plain = slider->grab().toImage();
    slider->setChapters({{0, ""}, {4500, ""}});
    const int mark = slider->xFor(4500);
    for (int x : {mark - 1, mark}) QVERIFY(brighter(plain, x, middle + 4));
    for (int x : {mark - 3, mark + 2, slider->xFor(0)}) QVERIFY(!brighter(plain, x, middle + 4));
    slider->setChapters({});
    QCOMPARE(slider->grab().toImage(), plain);

    slider->setLoop(1000, -1);
    QVERIFY(brighter(plain, slider->xFor(1000), middle + 6));
    QVERIFY(!brighter(plain, slider->xFor(1500), middle + 6));
    slider->setLoop(1000, 2000);
    for (double t : {1000.0, 1500.0, 2000.0}) QVERIFY(brighter(plain, slider->xFor(t), middle + 6));
    for (double t : {900.0, 2100.0}) QVERIFY(!brighter(plain, slider->xFor(t), middle + 6));
    slider->setLoop(-1, -1);
    QCOMPARE(slider->grab().toImage(), plain);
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
