// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/StartScreen.h"

#include <algorithm>
#include <functional>
#include <initializer_list>

#include <QEvent>
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include "app/StageView.h"
#include "app/Theme.h"

namespace chobi {
namespace {

constexpr int kButton = 44;
constexpr int kCompactButton = 28;
constexpr int kKey = 22;  // the shortcut on the button
constexpr int kHint = 20;
constexpr int kMinPicture = 72;
constexpr int kTwoColumns = 780;

QSize pictureSize(int width, int height) {
  const QSize size =
      kPictureShape.scaled(width, std::min(height, kMaxPictureHeight), Qt::KeepAspectRatio);
  return size.height() < kMinPicture ? QSize() : size;
}

// The pictures with the button below them; in a low, wide space beside them.
void placeOpen(StartLayout* out, const QRect& space, const QSize& button) {
  const int hintWidth =
      QFontMetrics(StageView::hintFont()).horizontalAdvance(StageView::hint()) + 4;
  if (space.height() < 170 && space.width() > 2 * space.height()) {
    const int text = std::max(button.width(), hintWidth);
    const bool hint = space.height() >= kButton + 8 + kHint && text + 8 <= space.width();
    const int column = hint ? text : button.width();
    const QSize picture = pictureSize(space.width() - column - 14, space.height());
    int x =
        space.x() + (space.width() - column - (picture.isEmpty() ? 0 : picture.width() + 14)) / 2;
    if (!picture.isEmpty()) {
      out->picture = QRect(QPoint(x, space.y() + (space.height() - picture.height()) / 2), picture);
      x += picture.width() + 14;
    }
    int y = space.y() + (space.height() - kButton - (hint ? 8 + kHint : 0)) / 2;
    out->button = QRect(QPoint(x + (column - button.width()) / 2, y), button);
    if (hint) out->hint = QRect(x, y + kButton + 8, column, kHint);
    return;
  }
  const bool hint = hintWidth <= space.width();
  const int below = kButton + (hint ? 12 + kHint : 0);
  const int gap = space.height() < 300 ? 8 : 20;
  const QSize picture =
      pictureSize(space.width(), std::min(space.height() - below - gap, space.height() * 6 / 10));
  int y =
      space.y() + (space.height() - below - (picture.isEmpty() ? 0 : picture.height() + gap)) / 2;
  if (!picture.isEmpty()) {
    out->picture = QRect(QPoint(space.x() + (space.width() - picture.width()) / 2, y), picture);
    y += picture.height() + gap;
  }
  out->button = QRect(QPoint(space.x() + (space.width() - button.width()) / 2, y), button);
  if (hint) out->hint = QRect(space.x(), y + kButton + 12, space.width(), kHint);
}

}  // namespace

int startListWidth(int width) { return width < kTwoColumns ? width : width * 54 / 100; }

StartLayout layoutStart(const QRect& space, const QSize& list, const OpenButton& button) {
  StartLayout out;
  out.space = space;
  if (list.isEmpty()) {
    placeOpen(&out, space, button.sizeFor(false));
    if (!space.contains(out.button)) out.button = out.hint = {};
    return out;
  }
  out.list = QRect(QPoint(0, 0), list);
  out.list.moveCenter(space.center());
  if (space.width() >= kTwoColumns) {
    // Side by side, the two of them in the middle.
    const int gap = std::min(64, space.width() / 24);
    const int side = std::min(space.width() - list.width() - 2 * gap, 440);
    out.list.moveLeft(space.x() + (space.width() - list.width() - gap - side) / 2);
    placeOpen(&out, {out.list.right() + 1 + gap, space.y(), side, space.height()},
              button.sizeFor(false));
    return out;
  }
  out.compactButton = true;
  const QSize picture =
      pictureSize(space.width(), std::min(space.height() - list.height() - 16, 220));
  if (!picture.isEmpty()) {
    const int y = space.y() + (space.height() - list.height() - 16 - picture.height()) / 2;
    out.picture = QRect(QPoint(space.x() + (space.width() - picture.width()) / 2, y), picture);
    out.list.moveTop(y + picture.height() + 16);
  }
  const QSize small = button.sizeFor(true);
  out.button = QRect(QPoint(out.list.right() + 1 - 10 - small.width(), out.list.y() + 10), small);
  return out;
}

OpenButton::OpenButton(QWidget* parent) : QAbstractButton(parent) {
  setObjectName(QStringLiteral("openVideo"));
  setFocusPolicy(Qt::NoFocus);
  setAttribute(Qt::WA_Hover);
  retranslate();
  hide();
}

void OpenButton::retranslate() {
  setText(tr("Open video"));
  setAccessibleName(text());
  update();
}

QSize OpenButton::sizeFor(bool compact) const {
  const QFontMetrics metrics(theme::font(compact ? 13 : 15, QFont::Medium));
  const int words = metrics.horizontalAdvance(text());
  return compact ? QSize(words + 24, kCompactButton) : QSize(22 + words + 12 + kKey + 12, kButton);
}

void OpenButton::setCompact(bool compact) {
  if (compact == compact_) return;
  compact_ = compact;
  update();
}

// A double-click counts as one click: one dialog is enough.
void OpenButton::mouseDoubleClickEvent(QMouseEvent* event) { event->accept(); }

void OpenButton::changeEvent(QEvent* event) {
  if (event->type() == QEvent::LanguageChange) retranslate();
  QAbstractButton::changeEvent(event);
}

void OpenButton::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const QRectF r = rect();
  const bool hover = underMouse();
  constexpr int kFlags = Qt::AlignVCenter | Qt::TextSingleLine;
  p.setFont(theme::font(compact_ ? 13 : 15, QFont::Medium));
  if (compact_) {
    if (hover || isDown()) {
      p.setPen(Qt::NoPen);
      p.setBrush(isDown() ? theme::kPressed : theme::kHover);
      p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    }
    p.setPen(theme::kAccentText);
    p.drawText(rect(), kFlags | Qt::AlignHCenter, text());
    return;
  }
  theme::paintAccent(&p, r, r.height() / 2,
                     isDown() ? theme::kAccent.darker(115)
                     : hover  ? theme::kAccent.lighter(110)
                              : theme::kAccent);
  p.setPen(theme::kOnAccent);
  p.drawText(rect().adjusted(22, 0, 0, 0), kFlags | Qt::AlignLeft, text());
  const QRectF key(width() - 12 - kKey, (height() - kKey) / 2.0, kKey, kKey);
  QColor cap = theme::kOnAccent;
  cap.setAlpha(38);
  p.setPen(Qt::NoPen);
  p.setBrush(cap);
  p.drawRoundedRect(key, 7, 7);
  p.setPen(theme::kOnAccent);
  p.setFont(theme::font(13, QFont::DemiBold));
  p.drawText(key, Qt::AlignCenter, QStringLiteral("O"));
}

// --- The pictures. All sizes are in units of kPictureShape. ---

namespace {

constexpr qreal kShadow = 16;  // how far it reaches

using Paint = std::function<void(QPainter*, const QRectF&)>;

QLinearGradient sky(const QRectF& r, std::initializer_list<std::pair<qreal, QColor>> stops) {
  QLinearGradient g(r.topLeft(), r.bottomLeft());
  for (const auto& [at, color] : stops) g.setColorAt(at, color);
  return g;
}

void halo(QPainter* p, const QPointF& centre, qreal radius, QColor color) {
  QRadialGradient g(centre, radius);
  g.setColorAt(0, color);
  color.setAlphaF(color.alphaF() * 0.35f);
  g.setColorAt(0.5, color);
  color.setAlphaF(0);
  g.setColorAt(1, color);
  p->setBrush(g);
  p->drawEllipse(centre, radius, radius);
}

// A hill line through points given as shares of the picture, filled down to its bottom.
void land(QPainter* p, const QRectF& r, std::initializer_list<QPointF> points,
          const QBrush& brush) {
  QPainterPath path(QPointF(r.x(), r.bottom()));
  QPointF last;
  bool first = true;
  for (const QPointF& share : points) {
    const QPointF at(r.x() + share.x() * r.width(), r.y() + share.y() * r.height());
    if (first) {
      path.lineTo(at);
    } else {
      const qreal middle = (last.x() + at.x()) / 2;
      path.cubicTo({middle, last.y()}, {middle, at.y()}, at);
    }
    first = false;
    last = at;
  }
  path.lineTo(r.bottomRight());
  path.closeSubpath();
  p->setBrush(brush);
  p->drawPath(path);
}

// A play mark: a triangle with soft corners around `rect`.
QPainterPath playMark(const QRectF& rect, qreal round) {
  QPainterPath triangle;
  triangle.moveTo(rect.topLeft());
  triangle.lineTo(rect.right(), rect.center().y());
  triangle.lineTo(rect.bottomLeft());
  triangle.closeSubpath();
  QPainterPathStroker stroke;
  stroke.setWidth(round);
  stroke.setJoinStyle(Qt::RoundJoin);
  return triangle.united(stroke.createStroke(triangle));
}

void paintDunes(QPainter* p, const QRectF& r) {
  p->fillRect(r, sky(r, {{0, QColor(0x4a, 0x35, 0x3a)},
                         {0.45, QColor(0xb8, 0x72, 0x3c)},
                         {0.75, QColor(0xf0, 0xb4, 0x62)}}));
  const QPointF sun(r.x() + r.width() * 0.27, r.y() + r.height() * 0.4);
  halo(p, sun, 46, QColor(0xff, 0xd9, 0x90, 150));
  p->setBrush(QColor(0xff, 0xe9, 0xbd));
  p->drawEllipse(sun, 13, 13);
  land(p, r, {{0, 0.66}, {0.3, 0.56}, {0.62, 0.7}, {1, 0.54}}, QColor(0xb0, 0x6a, 0x36));
  land(p, r, {{0, 0.72}, {0.42, 0.8}, {0.8, 0.66}, {1, 0.7}}, QColor(0x74, 0x43, 0x2c));
  land(p, r, {{0, 0.94}, {0.35, 0.8}, {0.8, 0.92}, {1, 0.86}}, QColor(0x3d, 0x28, 0x24));
}

void paintNight(QPainter* p, const QRectF& r) {
  p->fillRect(r, sky(r, {{0, QColor(0x0a, 0x1f, 0x31)}, {0.8, QColor(0x1c, 0x7f, 0x80)}}));
  p->setBrush(QColor(255, 255, 255, 170));
  for (const QPointF& s : {QPointF(0.4, 0.1), {0.58, 0.13}, {0.9, 0.1}, {0.92, 0.42}}) {
    p->drawEllipse(QPointF(r.x() + s.x() * r.width(), r.y() + s.y() * r.height()), 1, 1);
  }
  const QPointF moon(r.x() + r.width() * 0.74, r.y() + r.height() * 0.27);
  halo(p, moon, 34, QColor(0xbf, 0xf5, 0xee, 90));
  QPainterPath disc, bite;
  disc.addEllipse(moon, 11, 11);
  bite.addEllipse(moon + QPointF(-6, -3), 10, 10);
  p->setBrush(QColor(0xe9, 0xfb, 0xf6));
  p->drawPath(disc.subtracted(bite));
  land(p, r, {{0, 0.62}, {0.24, 0.44}, {0.5, 0.64}, {0.78, 0.5}, {1, 0.62}},
       QColor(0x1d, 0x86, 0x83));
  land(p, r, {{0, 0.72}, {0.3, 0.7}, {0.62, 0.6}, {1, 0.78}}, QColor(0x12, 0x55, 0x5b));
  land(p, r, {{0, 0.82}, {0.4, 0.88}, {0.75, 0.78}, {1, 0.84}}, QColor(0x0a, 0x2e, 0x38));
}

void paintRiver(QPainter* p, const QRectF& r) {
  const qreal shore = r.y() + r.height() * 0.64;
  p->fillRect(r, sky(r, {{0, QColor(0x12, 0x37, 0x44)},
                         {0.34, QColor(0x2d, 0x6a, 0x6b)},
                         {0.64, QColor(0xf2, 0xb5, 0x60)}}));
  const QPointF sun(r.x() + r.width() * 0.72, shore - 10);
  halo(p, sun, 70, QColor(0xff, 0xdc, 0x96, 170));
  p->setBrush(QColor(0xff, 0xec, 0xc4));
  p->drawEllipse(sun, 19, 19);
  land(p, r, {{0, 0.55}, {0.16, 0.52}, {0.4, 0.6}, {0.62, 0.615}, {0.86, 0.59}, {1, 0.54}},
       QColor(0x1b, 0x54, 0x58));

  const QRectF water(r.x(), shore, r.width(), r.bottom() - shore);
  p->fillRect(water, sky(water, {{0, QColor(0xc9, 0x96, 0x57)},
                                 {0.35, QColor(0x3a, 0x79, 0x74)},
                                 {1, QColor(0x0d, 0x38, 0x42)}}));
  const auto ripple = [&](qreal x, qreal y, qreal width, const QColor& color) {
    p->setBrush(color);
    p->drawRoundedRect(QRectF(x - width / 2, y, width, 2.2), 1.1, 1.1);
  };
  for (int i = 0; i < 6; ++i) {
    ripple(sun.x() + (i % 2 ? 4 : -3), shore + 4 + i * 6.5, 40 - i * 5,
           QColor(0xff, 0xe2, 0xa8, 190 - i * 26));
  }

  // The boat: a long hull with raised ends.
  const qreal x = r.x() + r.width() * 0.4, y = shore + 13;
  p->setBrush(QColor(0x08, 0x1d, 0x24));
  QPainterPath hull(QPointF(x - 50, y - 11));
  hull.quadTo(x - 26, y + 1, x, y + 1);
  hull.quadTo(x + 28, y + 1, x + 54, y - 13);
  hull.quadTo(x + 38, y + 14, x + 8, y + 14);
  hull.lineTo(x - 12, y + 14);
  hull.quadTo(x - 38, y + 13, x - 50, y - 11);
  p->drawPath(hull);
  p->drawRoundedRect(QRectF(x - 19, y - 78, 3, 82), 1.5, 1.5);
  const QRectF sail(x - 10, y - 68, 47, 54);
  const QPainterPath mark = playMark(sail, 8);
  QLinearGradient cloth(sail.topLeft(), sail.bottomRight());
  cloth.setColorAt(0, QColor(0x8d, 0xf5, 0xea));
  cloth.setColorAt(0.55, theme::kAccent);
  cloth.setColorAt(1, QColor(0x18, 0xb3, 0xa6));
  p->setBrush(cloth);
  p->drawPath(mark);
  ripple(x + 2, y + 18, 78, QColor(0x2e, 0xdc, 0xcb, 90));
  ripple(x + 6, y + 24, 46, QColor(0x2e, 0xdc, 0xcb, 60));
  ripple(x + 1, y + 30, 22, QColor(0x2e, 0xdc, 0xcb, 40));
}

// A soft shadow. Small, to be scaled up: it has no detail, and large ones take long to paint.
QImage shadowOf(const QSizeF& frame) {
  constexpr qreal kScale = 0.25;
  const QSizeF whole = frame + QSizeF(2 * kShadow, 2 * kShadow);
  QImage image((whole * kScale).toSize(), QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  QPainter p(&image);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(image.width() / whole.width(), image.height() / whole.height());
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(3, 8, 12, 13));
  for (int i = 0; i < 9; ++i) {
    const qreal in = kShadow + 3 - i * 1.7;
    p.drawRoundedRect(QRectF(QPointF(0, 0), whole).adjusted(in, in, -in, -in), 14 + i, 14 + i);
  }
  return image;
}

// A picture in a glass frame around `centre`, with its shadow.
void paintFramed(QPainter* p, const QPointF& centre, const QSizeF& size, qreal angle, qreal dim,
                 const Paint& picture) {
  p->save();
  // Upright first, and a little larger: far quicker than painting all of it at an angle.
  const qreal detail = p->worldTransform().m11() * 1.4;
  p->translate(centre);
  p->rotate(angle);
  QRectF frame(QPointF(0, 0), size);
  frame.moveCenter({0, 0});
  p->setRenderHint(QPainter::SmoothPixmapTransform);
  p->drawImage(frame.adjusted(-kShadow, -kShadow, kShadow, kShadow).translated(0, 7),
               shadowOf(size));
  theme::paintGlass(p, frame, 14, QColor(0x8f, 0xb3, 0xba, 150));
  const QRectF inside = frame.adjusted(7, 7, -7, -7);
  const QRectF flat(QPointF(0, 0), inside.size());
  QImage image((flat.size() * detail).toSize(), QImage::Format_RGB32);
  {
    QPainter q(&image);
    q.setRenderHint(QPainter::Antialiasing);
    q.scale(image.width() / flat.width(), image.height() / flat.height());
    q.setPen(Qt::NoPen);
    picture(&q, flat);
    q.setPen(Qt::NoPen);
    // Light on the glass
    q.setBrush(QColor(255, 255, 255, 16));
    q.drawPolygon(QPolygonF{flat.topLeft(),
                            {flat.width() * 0.42, 0},
                            {flat.width() * 0.14, flat.height()},
                            flat.bottomLeft()});
    if (dim > 0) q.fillRect(flat, QColor(12, 20, 28, qRound(dim * 255)));
  }
  QBrush brush(image);
  brush.setTransform(QTransform::fromTranslate(inside.x(), inside.y())
                         .scale(flat.width() / image.width(), flat.height() / image.height()));
  p->setPen(Qt::NoPen);
  p->setBrush(brush);
  p->drawRoundedRect(inside, 8, 8);
  p->restore();
}

// The frame the held file would go into.
void paintEmptyFrame(QPainter* p, const QPointF& centre, const QSizeF& size) {
  paintFramed(p, centre, size, 0, 0, [](QPainter* q, const QRectF& r) {
    q->fillRect(r, QColor(0x0c, 0x22, 0x2a));
    q->setPen(Qt::NoPen);
    halo(q, r.center(), r.width() * 0.5, QColor(0x2e, 0xdc, 0xcb, 95));
    QPen dash(theme::kAccent, 2, Qt::CustomDashLine, Qt::RoundCap);
    dash.setDashPattern({4, 4});
    q->setPen(dash);
    q->setBrush(Qt::NoBrush);
    q->drawRoundedRect(r.adjusted(9, 9, -9, -9), 7, 7);
    QRectF mark(0, 0, 40, 46);
    mark.moveCenter(r.center() + QPointF(4, 0));
    q->setPen(Qt::NoPen);
    q->setBrush(theme::kAccent);
    q->drawPath(playMark(mark, 8));
  });
}

}  // namespace

void paintPictures(QPainter* p, const QRectF& rect, bool waiting) {
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  p->translate(rect.topLeft());
  p->scale(rect.width() / kPictureShape.width(), rect.height() / kPictureShape.height());
  // The fan opens a little for the empty frame.
  const qreal turn = waiting ? 4 : 0, dim = waiting ? 0.4 : 0.14;
  paintFramed(p, {106, 106 + turn}, {168, 122}, -11 - turn, dim, paintDunes);
  paintFramed(p, {296, 104 + turn}, {168, 122}, 10 + turn, dim, paintNight);
  if (waiting) {
    paintEmptyFrame(p, {200, 142}, {236, 160});
  } else {
    paintFramed(p, {200, 146}, {236, 160}, -2, 0, paintRiver);
  }
  p->restore();
}

}  // namespace chobi
