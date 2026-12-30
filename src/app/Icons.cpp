// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Icons.h"

#include <initializer_list>
#include <utility>

#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QtMath>

namespace chobi {
namespace {

constexpr qreal kGrid = 24;  // glyphs are drawn on a 24x24 grid and scaled to fit
constexpr qreal kStroke = 1.75;

void usePen(QPainter* p, const QColor& color, qreal width = kStroke) {
  p->setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p->setBrush(Qt::NoBrush);
}

void drawLines(QPainter* p, std::initializer_list<QLineF> lines) {
  for (const QLineF& line : lines) p->drawLine(line);
}

void drawSpeaker(QPainter* p) {
  p->drawPolygon(QPolygonF{{3.5, 9.5}, {7, 9.5}, {12, 5.5}, {12, 18.5}, {7, 14.5}, {3.5, 14.5}});
}

// The four corners of a screen, pointing out (fullscreen) or in (leave fullscreen).
void drawCorners(QPainter* p, bool inward) {
  for (int i = 0; i < 4; ++i) {
    p->save();
    p->translate(12, 12);
    p->rotate(90 * i);
    p->translate(-12, -12);
    QPainterPath corner;
    if (inward) {
      corner.moveTo(4.5, 9);
      corner.lineTo(7, 9);
      corner.quadTo(9, 9, 9, 7);
      corner.lineTo(9, 4.5);
    } else {
      corner.moveTo(4.5, 9);
      corner.lineTo(4.5, 6.5);
      corner.quadTo(4.5, 4.5, 6.5, 4.5);
      corner.lineTo(9, 4.5);
    }
    p->drawPath(corner);
    p->restore();
  }
}

void drawGear(QPainter* p) {
  QPolygonF outline;
  for (int i = 0; i < 8; ++i) {
    for (const auto& [radius, offset] :
         {std::pair{6.9, -13.5}, {9.3, -8.5}, {9.3, 8.5}, {6.9, 13.5}}) {
      const qreal angle = qDegreesToRadians(45.0 * i - 90 + offset);
      outline << QPointF(12 + radius * qCos(angle), 12 + radius * qSin(angle));
    }
  }
  p->drawPolygon(outline);
  p->drawEllipse(QPointF(12, 12), 2.9, 2.9);
}

void drawGlyph(QPainter* p, Glyph glyph, const QColor& color) {
  usePen(p, color);
  switch (glyph) {
    case Glyph::Play:
      usePen(p, color, 2.25);
      p->setBrush(color);
      p->drawPolygon(QPolygonF{{9, 6.25}, {18, 12}, {9, 17.75}});
      break;
    case Glyph::Pause:
      usePen(p, color, 3.5);
      drawLines(p, {{8.75, 7, 8.75, 17}, {15.25, 7, 15.25, 17}});
      break;
    case Glyph::Volume:
      drawSpeaker(p);
      p->drawArc(QRectF(10.6, 8, 8, 8), -44 * 16, 88 * 16);
      p->drawArc(QRectF(5.6, 4.4, 15.2, 15.2), -45 * 16, 90 * 16);
      break;
    case Glyph::Muted:
      drawSpeaker(p);
      drawLines(p, {{16, 9.5, 21, 14.5}, {21, 9.5, 16, 14.5}});
      break;
    case Glyph::AudioTrack: {  // headphones: a band over the top and two ear cups
      QPainterPath band;
      band.moveTo(4, 15);
      band.lineTo(4, 12.5);
      band.arcTo(QRectF(4, 4.5, 16, 16), 180, -180);
      band.lineTo(20, 15);
      p->drawPath(band);
      p->drawRoundedRect(QRectF(3.5, 14, 4, 6), 1.6, 1.6);
      p->drawRoundedRect(QRectF(16.5, 14, 4, 6), 1.6, 1.6);
      break;
    }
    case Glyph::Subtitles:  // a screen with two lines of caption text
      p->drawRoundedRect(QRectF(3, 5, 18, 14), 3, 3);
      drawLines(p, {{7, 11.5, 8.5, 11.5}, {11.5, 11.5, 17, 11.5}, {7, 15, 12.5, 15}, {15.5, 15, 17, 15}});
      break;
    case Glyph::AddSubtitle: {  // the same screen, its corner making room for a plus
      QPainterPath screen;
      screen.moveTo(12.5, 19);
      screen.lineTo(6, 19);
      screen.quadTo(3, 19, 3, 16);
      screen.lineTo(3, 8);
      screen.quadTo(3, 5, 6, 5);
      screen.lineTo(18, 5);
      screen.quadTo(21, 5, 21, 8);
      screen.lineTo(21, 12.5);
      p->drawPath(screen);
      drawLines(p, {{7, 11.5, 8.5, 11.5}, {11.5, 11.5, 16, 11.5}, {7, 15, 11.5, 15}, {18, 15.5, 18, 21.5}, {15, 18.5, 21, 18.5}});
      break;
    }
    case Glyph::Chapters:  // a list with a mark before each line
      drawLines(p, {{9, 6.5, 20, 6.5}, {9, 12, 20, 12}, {9, 17.5, 20, 17.5}});
      drawLines(p, {{4.5, 6.5, 4.6, 6.5}, {4.5, 12, 4.6, 12}, {4.5, 17.5, 4.6, 17.5}});
      break;
    case Glyph::Repeat:  // two arrows chasing each other
      p->drawPolyline(QPolygonF{{4.5, 11}, {4.5, 7.5}, {19, 7.5}});
      p->drawPolyline(QPolygonF{{16.2, 4.7}, {19, 7.5}, {16.2, 10.3}});
      p->drawPolyline(QPolygonF{{19.5, 13}, {19.5, 16.5}, {5, 16.5}});
      p->drawPolyline(QPolygonF{{7.8, 13.7}, {5, 16.5}, {7.8, 19.3}});
      break;
    case Glyph::Fullscreen: drawCorners(p, false); break;
    case Glyph::ExitFullscreen: drawCorners(p, true); break;
    case Glyph::Settings: drawGear(p); break;
    case Glyph::Minimize: p->drawLine(QPointF(5.5, 12), QPointF(18.5, 12)); break;
    case Glyph::Close:
      drawLines(p, {{6.5, 6.5, 17.5, 17.5}, {17.5, 6.5, 6.5, 17.5}});
      break;
    case Glyph::Folder: {
      QPainterPath folder;
      folder.moveTo(3.5, 7.5);
      folder.quadTo(3.5, 5.5, 5.5, 5.5);
      folder.lineTo(9, 5.5);
      folder.lineTo(11, 7.5);
      folder.lineTo(18.5, 7.5);
      folder.quadTo(20.5, 7.5, 20.5, 9.5);
      folder.lineTo(20.5, 16.5);
      folder.quadTo(20.5, 18.5, 18.5, 18.5);
      folder.lineTo(5.5, 18.5);
      folder.quadTo(3.5, 18.5, 3.5, 16.5);
      folder.closeSubpath();
      p->drawPath(folder);
      break;
    }
    case Glyph::Speed:  // a gauge
      p->drawArc(QRectF(3.5, 4.25, 17, 17), -30 * 16, 240 * 16);
      p->drawLine(QPointF(12, 13), QPointF(15.8, 9.2));
      break;
    case Glyph::Update:
      drawLines(p, {{12, 4, 12, 14.5}, {7.5, 10, 12, 14.5}, {16.5, 10, 12, 14.5}, {5, 19, 19, 19}});
      break;
    case Glyph::Alert:
      usePen(p, color, 3);
      drawLines(p, {{12, 5.5, 12, 13.2}, {12, 18, 12, 18.1}});
      break;
    case Glyph::Check:
      usePen(p, color, 2.25);
      p->drawPolyline(QPolygonF{{5, 12.5}, {10, 17.5}, {19, 7}});
      break;
    case Glyph::Next:
    case Glyph::Previous: {  // a triangle against a bar; mirrored for Previous
      const bool next = glyph == Glyph::Next;
      const auto x = [next](qreal v) { return next ? v : kGrid - v; };
      p->drawPolygon(QPolygonF{{x(6.5), 6.5}, {x(14.5), 12}, {x(6.5), 17.5}});
      p->drawLine(QPointF(x(17.75), 6.5), QPointF(x(17.75), 17.5));
      break;
    }
    case Glyph::Plus: drawLines(p, {{12, 5.5, 12, 18.5}, {5.5, 12, 18.5, 12}}); break;
    case Glyph::Minus: drawLines(p, {{5.5, 12, 18.5, 12}}); break;
    case Glyph::Reset:  // an arrow turning back
      p->drawArc(QRectF(5, 5.5, 14, 14), -130 * 16, 270 * 16);
      p->drawPolyline(QPolygonF{{5.2, 4.2}, {5.9, 8.7}, {10.4, 8}});
      break;
    case Glyph::Picture:  // a wide picture on a taller screen
      p->drawRoundedRect(QRectF(3, 4.5, 18, 15), 3, 3);
      drawLines(p, {{3.5, 9, 20.5, 9}, {3.5, 15, 20.5, 15}});
      break;
    case Glyph::Screenshot: {  // a camera
      QPainterPath body;
      body.moveTo(6, 7.5);
      body.lineTo(8, 7.5);
      body.lineTo(9.5, 5);
      body.lineTo(14.5, 5);
      body.lineTo(16, 7.5);
      body.lineTo(18, 7.5);
      body.quadTo(21, 7.5, 21, 10.5);
      body.lineTo(21, 16);
      body.quadTo(21, 19, 18, 19);
      body.lineTo(6, 19);
      body.quadTo(3, 19, 3, 16);
      body.lineTo(3, 10.5);
      body.quadTo(3, 7.5, 6, 7.5);
      p->drawPath(body);
      p->drawEllipse(QPointF(12, 13), 3.4, 3.4);
      break;
    }
    case Glyph::Clip:  // scissors
      p->drawEllipse(QPointF(6.5, 6.5), 2.8, 2.8);
      p->drawEllipse(QPointF(6.5, 17.5), 2.8, 2.8);
      drawLines(p, {{8.8, 8.2, 20, 17.5}, {8.8, 15.8, 20, 6.5}});
      break;
    case Glyph::OnTop:  // a pin
      p->drawPolygon(QPolygonF{{8.5, 4}, {15.5, 4}, {14.5, 10}, {17.5, 14}, {6.5, 14}, {9.5, 10}});
      p->drawLine(QPointF(12, 14), QPointF(12, 20.5));
      break;
    case Glyph::MiniPlayer:  // a small window in the corner of a screen
      p->drawRoundedRect(QRectF(3, 5, 18, 14), 3, 3);
      p->setBrush(color);
      p->drawRoundedRect(QRectF(12.5, 12, 5.5, 4), 0.8, 0.8);
      break;
    case Glyph::Queue:  // a list, and what plays next
      drawLines(p, {{4, 6, 20, 6}, {4, 11.5, 12, 11.5}, {4, 17, 12, 17}});
      p->drawPolygon(QPolygonF{{15.5, 11}, {20.5, 14.25}, {15.5, 17.5}});
      break;
    case Glyph::Sleep: {  // a moon
      QPainterPath moon;
      moon.moveTo(19.5, 14.5);
      moon.arcTo(QRectF(4, 4, 16, 16), -22, -226);
      moon.quadTo(8, 14.5, 19.5, 14.5);
      moon.closeSubpath();
      p->drawPath(moon);
      break;
    }
    case Glyph::Keyboard:
      p->drawRoundedRect(QRectF(2.5, 6, 19, 12), 3, 3);
      drawLines(p, {{6.5, 10, 6.6, 10},
                    {10.2, 10, 10.3, 10},
                    {13.8, 10, 13.9, 10},
                    {17.4, 10, 17.5, 10},
                    {8, 14, 16, 14}});
      break;
    case Glyph::Chevron: p->drawPolyline(QPolygonF{{9.5, 6}, {15.5, 12}, {9.5, 18}}); break;
  }
}

class GlyphIconEngine final : public QIconEngine {
 public:
  GlyphIconEngine(Glyph glyph, const QColor& color, const QColor& selected)
      : glyph_(glyph), color_(color), selected_(selected) {}

  void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override {
    QColor color = mode == QIcon::Selected ? selected_ : color_;
    if (mode == QIcon::Disabled) color.setAlphaF(color.alphaF() * 0.4);
    const qreal side = qMin(rect.width(), rect.height());
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(rect.x() + (rect.width() - side) / 2, rect.y() + (rect.height() - side) / 2);
    painter->scale(side / kGrid, side / kGrid);
    drawGlyph(painter, glyph_, color);
    painter->restore();
  }

  QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
    return scaledPixmap(size, mode, state, 1.0);
  }

  QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state,
                       qreal scale) override {
    QPixmap pixmap(size * scale);
    pixmap.fill(Qt::transparent);
    {
      QPainter painter(&pixmap);
      paint(&painter, pixmap.rect(), mode, state);
    }
    pixmap.setDevicePixelRatio(scale);
    return pixmap;
  }

  QIconEngine* clone() const override {
    return new GlyphIconEngine(glyph_, color_, selected_);
  }

 private:
  Glyph glyph_;
  QColor color_;
  QColor selected_;
};

}  // namespace

QIcon glyphIcon(Glyph glyph, const QColor& color, const QColor& selected) {
  return QIcon(new GlyphIconEngine(glyph, color, selected.isValid() ? selected : color));
}

}  // namespace chobi
