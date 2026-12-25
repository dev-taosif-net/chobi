// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QProxyStyle>

namespace chobi {

// Draws the handful of controls Chobi uses in its own look, the same on every desktop, and
// leaves everything else to Fusion with the dark palette.
//
// Dynamic properties that pick a variant:
//   QToolButton "round"    one of the player's flat round buttons; required for the next two
//   QToolButton "accent"   the filled round play button
//   QToolButton "danger"   red when hovered (Close)
//   QPushButton "accent"   filled, like a default button
//   QPushButton "plain"    text only
//   QSlider     "accent"   progress in the accent colour
//   QSlider     "knob"     handle diameter in pixels (default 14)
class Style final : public QProxyStyle {
  Q_OBJECT

 public:
  Style();

  int pixelMetric(PixelMetric metric, const QStyleOption* option,
                  const QWidget* widget) const override;
  int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                QStyleHintReturn* returnData) const override;
  QSize sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& contents,
                         const QWidget* widget) const override;
  QRect subElementRect(SubElement element, const QStyleOption* option,
                       const QWidget* widget) const override;
  QRect subControlRect(ComplexControl control, const QStyleOptionComplex* option,
                       SubControl subControl, const QWidget* widget) const override;
  void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                     const QWidget* widget) const override;
  void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                   const QWidget* widget) const override;
  void drawComplexControl(ComplexControl control, const QStyleOptionComplex* option,
                          QPainter* painter, const QWidget* widget) const override;
};

}  // namespace chobi
