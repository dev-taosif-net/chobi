// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/GlassPanel.h"

#include <algorithm>

#include <QEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>

namespace chobi {

GlassPanel::GlassPanel(QWidget* parent, const QColor& tint) : QWidget(parent), tint_(tint) {}

void GlassPanel::setRadius(qreal radius) {
  if (radius == radius_) return;
  radius_ = radius;
  update();
}

void GlassPanel::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  theme::paintGlass(&painter, rect(), radius(), tint_);
}

void GlassPanel::mouseDoubleClickEvent(QMouseEvent* event) { event->accept(); }

GlassLabel::GlassLabel(QWidget* parent) : GlassPanel(parent) {
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setFont(theme::font(14, QFont::Medium));
}

void GlassLabel::setText(const QString& text) {
  if (text == text_) return;
  text_ = text;
  updateGeometry();
  update();
}

void GlassLabel::setMaximumTextWidth(int width) { maxTextWidth_ = width; }

QSize GlassLabel::sizeHint() const {
  return {std::min(fontMetrics().horizontalAdvance(text_), maxTextWidth_) + 36, 36};
}

void GlassLabel::paintEvent(QPaintEvent* event) {
  GlassPanel::paintEvent(event);
  QPainter painter(this);
  painter.setPen(theme::kText);
  painter.drawText(rect(), Qt::AlignCenter,
                   fontMetrics().elidedText(text_, Qt::ElideMiddle, width() - 34));
}

GlassTracker::GlassTracker(IVideoSurface* surface, QWidget* widget, QObject* parent)
    : QObject(parent), surface_(surface), widget_(widget) {
  // Menus and dialogs stay where they are on the screen when the player's window moves.
  if (widget) widget->window()->installEventFilter(this);
}

void GlassTracker::track(GlassPanel* panel) { track(panel, -1); }

void GlassTracker::track(QWidget* panel, qreal radius) {
  entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                [](const Entry& e) { return e.panel.isNull(); }),
                 entries_.end());
  entries_.push_back({panel, radius});
  panel->installEventFilter(this);
  schedule();
}

void GlassTracker::setEnabled(bool enabled) {
  if (enabled == enabled_) return;
  enabled_ = enabled;
  schedule();
}

std::vector<GlassRegion> GlassTracker::regions() const {
  std::vector<GlassRegion> out;
  if (!enabled_ || !widget_) return out;
  const QPoint origin = widget_->mapToGlobal(QPoint(0, 0));
  // Wayland tells no window where it is, so a dialog's place over the picture is unknown.
  static const bool wayland =
      QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
  for (const Entry& e : entries_) {
    if (!e.panel || !e.panel->isVisible()) continue;
    const QRectF rect(e.panel->mapToGlobal(QPoint(0, 0)) - origin, e.panel->size());
    if (!rect.intersects(widget_->rect())) continue;
    if (wayland && e.panel->windowType() == Qt::Dialog) continue;
    const auto* panel = qobject_cast<const GlassPanel*>(e.panel.data());
    out.push_back({rect, panel ? panel->radius() : std::min(e.radius, rect.height() / 2)});
  }
  return out;
}

bool GlassTracker::eventFilter(QObject* watched, QEvent* event) {
  switch (event->type()) {
    case QEvent::Show:
    case QEvent::Hide:
    case QEvent::Move:
    case QEvent::Resize: schedule(); break;
    default: break;
  }
  return QObject::eventFilter(watched, event);
}

void GlassTracker::schedule() {
  if (scheduled_ || !surface_) return;
  scheduled_ = true;  // several panels usually change together: tell the surface once
  QMetaObject::invokeMethod(this, [this] { update(); }, Qt::QueuedConnection);
}

void GlassTracker::flush() {
  if (scheduled_) update();
}

void GlassTracker::update() {
  scheduled_ = false;
  std::vector<GlassRegion> now = regions();
  if (now == sent_ || !widget_) return;
  sent_ = now;
  surface_->setGlassRegions(std::move(now));
}

}  // namespace chobi
