// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Style.h"

#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QStyleOption>
#include <QToolButton>

#include "app/GlassMenu.h"
#include "app/Icons.h"
#include "app/Theme.h"

namespace chobi {
namespace {

constexpr int kTrackHeight = 4;
constexpr QSize kSwitch(42, 24);
constexpr int kSwitchGap = 20;
constexpr int kMenuRow = 36;
constexpr int kMenuSubmenuRow = 46;
constexpr int kCompactMenuRow = 30;  // see GlassMenu::fitInto()
constexpr int kCompactSubmenuRow = 38;
constexpr int kMenuSeparator = 13;
constexpr int kMenuIcon = 18;
constexpr int kMenuScroller = 24;
constexpr int kScrollBar = 10;
constexpr int kScrollHandleMin = 32;

bool flag(const QWidget* widget, const char* name) {
  return widget && widget->property(name).toBool();
}

int knobSize(const QWidget* widget) {
  const QVariant v = widget ? widget->property("knob") : QVariant();
  return v.isValid() ? v.toInt() : 14;
}

void fillRound(QPainter* p, const QRectF& rect, qreal radius, const QColor& color) {
  p->setPen(Qt::NoPen);
  p->setBrush(color);
  p->drawRoundedRect(rect, radius, radius);
}

// Keyboard focus only: a ring after every mouse click would be noise.
void focusRing(QPainter* p, const QRectF& rect, qreal radius, QStyle::State state) {
  if (!(state & QStyle::State_HasFocus) || !(state & QStyle::State_KeyboardFocusChange)) return;
  p->setPen(QPen(theme::kAccentText, 2));
  p->setBrush(Qt::NoBrush);
  p->drawRoundedRect(rect.adjusted(1, 1, -1, -1), radius - 1, radius - 1);
}

QColor faded(QColor c, bool enabled) {
  if (!enabled) c.setAlphaF(c.alphaF() * 0.42f);
  return c;
}

void drawMenuItem(const QStyleOptionMenuItem* o, QPainter* p) {
  const QRect r = o->rect;
  p->setRenderHint(QPainter::Antialiasing);
  if (o->menuItemType == QStyleOptionMenuItem::Separator) {
    p->fillRect(QRect(r.x() + 10, r.center().y(), r.width() - 20, 1), theme::kLine);
    return;
  }
  const bool enabled = o->state & QStyle::State_Enabled;
  const bool selected = enabled && (o->state & QStyle::State_Selected);
  const bool submenu = o->menuItemType == QStyleOptionMenuItem::SubMenu;
  // Submenu rows share a card (see GlassMenu): their highlight stays inside its edge.
  if (selected) fillRound(p, submenu ? r.adjusted(4, 3, -4, -3) : r, 10, theme::kHover);

  QString text = o->text, right;
  if (const qsizetype tab = text.indexOf(QLatin1Char('\t')); tab >= 0) {
    right = text.mid(tab + 1);
    text.truncate(tab);
  }

  QRect content = r.adjusted(10, 0, -12, 0);
  if (submenu) {
    const QRect chip(content.x(), r.center().y() - 14, 30, 30);
    if (selected) {
      theme::paintAccent(p, chip, 9);
    } else {
      fillRound(p, chip, 9, theme::kHover);
    }
    QRect icon(0, 0, kMenuIcon, kMenuIcon);
    icon.moveCenter(chip.center());
    o->icon.paint(p, icon, Qt::AlignCenter,
                  selected ? QIcon::Selected : enabled ? QIcon::Normal : QIcon::Disabled);
    content.setLeft(chip.right() + 12);
    const QRect chevron(content.right() - 15, r.center().y() - 7, 16, 16);
    glyphIcon(Glyph::Chevron, theme::kDimText).paint(p, chevron);
    content.setRight(chevron.left() - 8);
  } else {
    const QRect slot(content.x(), r.center().y() - kMenuIcon / 2 + 1, kMenuIcon, kMenuIcon);
    if (o->checkType != QStyleOptionMenuItem::NotCheckable) {
      if (o->checked) glyphIcon(Glyph::Check, theme::kAccentText).paint(p, slot);
    } else if (!o->icon.isNull()) {
      o->icon.paint(p, slot, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
    }
    content.setLeft(slot.right() + 11);
  }

  constexpr int kFlags = Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextHideMnemonic;
  if (!right.isEmpty()) {
    p->setFont(theme::font(submenu ? 13 : 12));
    p->setPen(faded(theme::kDimText, enabled));
    p->drawText(content, kFlags | Qt::AlignRight, right);
  }
  p->setFont(submenu ? theme::font(14, QFont::Medium) : o->font);
  p->setPen(faded(theme::kText, enabled));
  p->drawText(content, kFlags | Qt::AlignLeft, text);
}

// The row at the end of a menu taller than the screen, for the items beyond it.
void drawMenuScroller(const QStyleOptionMenuItem* o, QPainter* p) {
  const bool down = o->state & QStyle::State_DownArrow;
  p->translate(QRectF(o->rect).center());
  p->rotate(down ? 90 : -90);  // the glyph points right
  glyphIcon(Glyph::Chevron, theme::kDimText).paint(p, QRect(-8, -8, 16, 16));
}

void drawSwitch(const QStyleOptionButton* o, QPainter* p, const QRect& rect) {
  const bool on = o->state & QStyle::State_On;
  const bool enabled = o->state & QStyle::State_Enabled;
  const bool hover = enabled && (o->state & QStyle::State_MouseOver);
  p->setRenderHint(QPainter::Antialiasing);
  QColor track = on ? theme::kAccent : hover ? theme::kTrack : theme::kPressed;
  if (on && hover) track = track.lighter(108);
  fillRound(p, rect, rect.height() / 2.0, faded(track, enabled));
  const int d = rect.height() - 8;
  const QRect knob(on ? rect.right() - 3 - d : rect.x() + 4, rect.y() + 4, d, d);
  fillRound(p, knob, d / 2.0, faded(on ? theme::kOnAccent : theme::kText, enabled));
}

void drawPill(const QStyleOptionButton* o, QPainter* p, const QWidget* w) {
  const bool enabled = o->state & QStyle::State_Enabled;
  const bool hover = enabled && (o->state & QStyle::State_MouseOver);
  const bool down = enabled && (o->state & (QStyle::State_Sunken | QStyle::State_On));
  const bool plain = flag(w, "plain");
  const bool accent = !plain && (flag(w, "accent") ||
                                 (o->features & QStyleOptionButton::DefaultButton));
  const QRectF r = o->rect;
  const qreal radius = r.height() / 2;
  p->setRenderHint(QPainter::Antialiasing);
  if (accent) {
    theme::paintAccent(p, r, radius,
                       faded(down    ? theme::kAccent.darker(115)
                             : hover ? theme::kAccent.lighter(110)
                                     : theme::kAccent,
                             enabled));
  } else if (plain) {
    if (hover || down) fillRound(p, r, radius, down ? theme::kPressed : theme::kHover);
  } else {
    fillRound(p, r, radius, down ? theme::kTrack : hover ? theme::kPressed : theme::kButton);
    p->setPen(QPen(theme::kLine, 1));
    p->setBrush(Qt::NoBrush);
    p->drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), radius - 0.5, radius - 0.5);
  }
  p->setFont(theme::font(14, QFont::Medium));
  p->setPen(faded(accent ? theme::kOnAccent : plain ? theme::kAccentText : theme::kText, enabled));
  p->drawText(o->rect, Qt::AlignCenter | Qt::TextSingleLine | Qt::TextHideMnemonic, o->text);
  focusRing(p, r, radius, o->state);
}

void drawToolButton(const QStyleOptionToolButton* o, QPainter* p, const QWidget* w) {
  const bool enabled = o->state & QStyle::State_Enabled;
  const bool hover = enabled && (o->state & QStyle::State_MouseOver);
  const bool down = enabled && (o->state & (QStyle::State_Sunken | QStyle::State_On));
  const QRectF r = o->rect;
  const qreal radius = qMin(r.width(), r.height()) / 2;
  p->setRenderHint(QPainter::Antialiasing);
  if (flag(w, "accent")) {
    theme::paintAccent(p, r, radius,
                       down    ? theme::kAccent.darker(115)
                       : hover ? theme::kAccent.lighter(110)
                               : theme::kAccent);
  } else if (flag(w, "danger") && (hover || down)) {
    fillRound(p, r, radius, down ? theme::kDanger.darker(120) : theme::kDanger);
  } else if (hover || down) {
    fillRound(p, r, radius, down ? theme::kPressed : theme::kHover);
  }
  if (!o->icon.isNull()) {
    QRect icon(QPoint(0, 0), o->iconSize);
    icon.moveCenter(o->rect.center() + QPoint(o->rect.width() % 2 ? 0 : 1, o->rect.height() % 2 ? 0 : 1));
    o->icon.paint(p, icon, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
  } else {
    p->setFont(o->font);
    p->setPen(faded(theme::kText, enabled));
    p->drawText(o->rect, Qt::AlignCenter, o->text);
  }
  focusRing(p, r, radius, o->state);
}

void drawSlider(const QStyleOptionSlider* o, QPainter* p, const QRect& groove, const QRect& handle,
                const QWidget* w) {
  const bool enabled = o->state & QStyle::State_Enabled;
  p->setRenderHint(QPainter::Antialiasing);
  const QRectF track(groove.x(), groove.center().y() - kTrackHeight / 2.0 + 0.5, groove.width(),
                     kTrackHeight);
  fillRound(p, track, kTrackHeight / 2.0, enabled ? theme::kTrack : theme::kTrackOff);
  if (!enabled) return;  // nothing to seek in: no handle either
  QRectF played = track;
  played.setRight(handle.center().x() + 0.5);
  fillRound(p, played, kTrackHeight / 2.0, flag(w, "accent") ? theme::kAccent : theme::kText);
  fillRound(p, handle, handle.width() / 2.0, theme::kText);
}

}  // namespace

Style::Style() : QProxyStyle(QStringLiteral("fusion")) {}

int Style::pixelMetric(PixelMetric metric, const QStyleOption* option,
                       const QWidget* widget) const {
  switch (metric) {
    case PM_SliderLength:
    case PM_SliderThickness:
    case PM_SliderControlThickness: return knobSize(widget);
    case PM_MenuPanelWidth: return 0;
    case PM_ScrollBarExtent: return kScrollBar;
    case PM_ScrollBarSliderMin: return kScrollHandleMin;
    case PM_MenuHMargin:
    case PM_MenuVMargin: return GlassMenu::kPadding;
    case PM_MenuScrollerHeight: return kMenuScroller;
    // From the edge of the items: past the padding, so a submenu touches its menu. A gap between
    // them breaks the rules of Wayland, and GNOME closes such a submenu at once.
    case PM_SubMenuOverlap: return GlassMenu::kPadding + 1;
    case PM_IndicatorWidth: return widget && widget->inherits("QCheckBox")
                                       ? kSwitch.width()
                                       : QProxyStyle::pixelMetric(metric, option, widget);
    case PM_IndicatorHeight: return widget && widget->inherits("QCheckBox")
                                        ? kSwitch.height()
                                        : QProxyStyle::pixelMetric(metric, option, widget);
    default: return QProxyStyle::pixelMetric(metric, option, widget);
  }
}

int Style::styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                     QStyleHintReturn* returnData) const {
  switch (hint) {
    case SH_EtchDisabledText:
    case SH_DitherDisabledText:
    case SH_UnderlineShortcut: return 0;
    case SH_Menu_Scrollable: return 1;  // not columns side by side when there are many chapters
    default: return QProxyStyle::styleHint(hint, option, widget, returnData);
  }
}

QSize Style::sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& contents,
                              const QWidget* widget) const {
  switch (type) {
    case CT_MenuItem:
      if (const auto* o = qstyleoption_cast<const QStyleOptionMenuItem*>(option)) {
        const bool compact = flag(widget, "compact");
        if (o->menuItemType == QStyleOptionMenuItem::Separator) return {20, kMenuSeparator};
        if (o->menuItemType == QStyleOptionMenuItem::SubMenu) {
          return {contents.width() + 118, compact ? kCompactSubmenuRow : kMenuSubmenuRow};
        }
        const int shortcutGap = o->text.contains(QLatin1Char('\t')) ? 16 : 0;
        return {contents.width() + 10 + kMenuIcon + 10 + 14 + shortcutGap,
                compact ? kCompactMenuRow : kMenuRow};
      }
      break;
    case CT_CheckBox:
      return {contents.width() + kSwitchGap + kSwitch.width(),
              qMax(contents.height(), kSwitch.height())};
    case CT_PushButton:
      if (const auto* o = qstyleoption_cast<const QStyleOptionButton*>(option)) {
        const int text = QFontMetrics(theme::font(14, QFont::Medium))
                             .size(Qt::TextShowMnemonic, o->text)
                             .width();
        return {qMax(68, text + 36), 36};
      }
      break;
    default: break;
  }
  return QProxyStyle::sizeFromContents(type, option, contents, widget);
}

QRect Style::subElementRect(SubElement element, const QStyleOption* option,
                            const QWidget* widget) const {
  // Check boxes are switches: the label first, the switch at the far end, all of it clickable.
  switch (element) {
    case SE_CheckBoxIndicator: {
      QRect r(QPoint(0, 0), kSwitch);
      r.moveCenter(option->rect.center());
      r.moveRight(option->rect.right());
      return visualRect(option->direction, option->rect, r);
    }
    case SE_CheckBoxContents:
      return visualRect(option->direction, option->rect,
                        option->rect.adjusted(0, 0, -kSwitch.width() - kSwitchGap, 0));
    case SE_CheckBoxClickRect:
    case SE_CheckBoxFocusRect: return option->rect;
    default: return QProxyStyle::subElementRect(element, option, widget);
  }
}

QRect Style::subControlRect(ComplexControl control, const QStyleOptionComplex* option,
                            SubControl subControl, const QWidget* widget) const {
  const auto* o = qstyleoption_cast<const QStyleOptionSlider*>(option);
  if (control == CC_ScrollBar && o) {  // only a handle, no buttons at the ends
    const bool upright = o->orientation == Qt::Vertical;
    const QRect r = o->rect;
    const int length = upright ? r.height() : r.width();
    const qint64 range = qint64{o->maximum} - o->minimum;
    int handle = length;
    if (range > 0) {
      handle = static_cast<int>(qint64{length} * o->pageStep / (range + o->pageStep));
      handle = qBound(qMin(kScrollHandleMin, length), handle, length);
    }
    const int at = sliderPositionFromValue(o->minimum, o->maximum, o->sliderPosition,
                                           length - handle, o->upsideDown);
    const auto part = [&](int from, int size) {
      return upright ? QRect(r.x(), r.y() + from, r.width(), size)
                     : QRect(r.x() + from, r.y(), size, r.height());
    };
    switch (subControl) {
      case SC_ScrollBarGroove: return r;
      case SC_ScrollBarSlider: return part(at, handle);
      case SC_ScrollBarSubPage: return part(0, at);
      case SC_ScrollBarAddPage: return part(at + handle, length - at - handle);
      default: return {};
    }
  }
  if (control == CC_Slider && o && o->orientation == Qt::Horizontal) {
    const int knob = knobSize(widget);
    const QRect r = o->rect;
    const int y = r.y() + (r.height() - knob) / 2;
    if (subControl == SC_SliderGroove) return {r.x(), y, r.width(), knob};
    if (subControl == SC_SliderHandle) {
      const int x = sliderPositionFromValue(o->minimum, o->maximum, o->sliderPosition,
                                            r.width() - knob, o->upsideDown);
      return {r.x() + x, y, knob, knob};
    }
    return {};
  }
  return QProxyStyle::subControlRect(control, option, subControl, widget);
}

void Style::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                          const QWidget* widget) const {
  switch (element) {
    case PE_PanelMenu:
      // Chobi's menus paint their own glass; any other (a text field's, say) gets a plain panel.
      if (!qobject_cast<const GlassMenu*>(widget)) {
        painter->fillRect(option->rect, option->palette.base());
      }
      return;
    case PE_FrameMenu: return;
    case PE_PanelTipLabel:
      painter->fillRect(option->rect, option->palette.toolTipBase());
      return;
    default: QProxyStyle::drawPrimitive(element, option, painter, widget);
  }
}

void Style::drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                        const QWidget* widget) const {
  switch (element) {
    case CE_MenuItem:
      if (const auto* o = qstyleoption_cast<const QStyleOptionMenuItem*>(option)) {
        painter->save();
        drawMenuItem(o, painter);
        painter->restore();
        return;
      }
      break;
    case CE_MenuScroller:
      if (const auto* o = qstyleoption_cast<const QStyleOptionMenuItem*>(option)) {
        painter->save();
        drawMenuScroller(o, painter);
        painter->restore();
        return;
      }
      break;
    case CE_MenuEmptyArea:
    case CE_MenuHMargin:
    case CE_MenuVMargin: return;
    case CE_PushButton:
      if (const auto* o = qstyleoption_cast<const QStyleOptionButton*>(option)) {
        painter->save();
        drawPill(o, painter, widget);
        painter->restore();
        return;
      }
      break;
    case CE_CheckBox:
      if (const auto* o = qstyleoption_cast<const QStyleOptionButton*>(option)) {
        painter->save();
        const QRect indicator = subElementRect(SE_CheckBoxIndicator, o, widget);
        drawSwitch(o, painter, indicator);
        focusRing(painter, QRectF(indicator).adjusted(-3, -3, 3, 3), indicator.height() / 2.0 + 3,
                  o->state);
        const QRect label = subElementRect(SE_CheckBoxContents, o, widget);
        if (widget) painter->setFont(widget->font());
        painter->setPen(faded(theme::kText, o->state & State_Enabled));
        painter->drawText(label, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextHideMnemonic,
                          o->fontMetrics.elidedText(o->text, Qt::ElideRight, label.width()));
        painter->restore();
        return;
      }
      break;
    default: break;
  }
  QProxyStyle::drawControl(element, option, painter, widget);
}

void Style::drawComplexControl(ComplexControl control, const QStyleOptionComplex* option,
                               QPainter* painter, const QWidget* widget) const {
  if (control == CC_Slider) {
    const auto* o = qstyleoption_cast<const QStyleOptionSlider*>(option);
    if (o && o->orientation == Qt::Horizontal) {
      painter->save();
      drawSlider(o, painter, subControlRect(CC_Slider, o, SC_SliderGroove, widget),
                 subControlRect(CC_Slider, o, SC_SliderHandle, widget), widget);
      painter->restore();
      return;
    }
  }
  // Only the player's own flat buttons: a Qt file dialog keeps Fusion's.
  if (control == CC_ScrollBar) {
    if (const auto* o = qstyleoption_cast<const QStyleOptionSlider*>(option)) {
      if (o->maximum <= o->minimum) return;
      const QRectF handle =
          QRectF(subControlRect(CC_ScrollBar, o, SC_ScrollBarSlider, widget)).adjusted(2, 2, -2, -2);
      const bool held = o->state & State_Sunken;
      const bool over = (o->state & State_MouseOver) && (o->activeSubControls & SC_ScrollBarSlider);
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing);
      fillRound(painter, handle, qMin(handle.width(), handle.height()) / 2,
                held || over ? theme::kTrack : theme::kPressed);
      painter->restore();
      return;
    }
  }
  if (control == CC_ToolButton && flag(widget, "round")) {
    if (const auto* o = qstyleoption_cast<const QStyleOptionToolButton*>(option)) {
      painter->save();
      drawToolButton(o, painter, widget);
      painter->restore();
      return;
    }
  }
  QProxyStyle::drawComplexControl(control, option, painter, widget);
}

}  // namespace chobi
