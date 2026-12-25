// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include <QColor>
#include <QPointer>
#include <QWidget>

#include "app/Theme.h"
#include "engine/IVideoSurface.h"

namespace chobi {

// A floating frosted-glass panel: rounded, translucent, with a lit edge. Paints itself; children
// go on top.
class GlassPanel : public QWidget {
  Q_OBJECT

 public:
  explicit GlassPanel(QWidget* parent = nullptr, const QColor& tint = theme::kBarTint);

  // Corner radius. Capped at half the height, so a large value makes a capsule.
  qreal radius() const { return qMin(radius_, height() / 2.0); }
  void setRadius(qreal radius);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;  // not a fullscreen toggle

 private:
  QColor tint_;
  qreal radius_ = 28;
};

// One line of text in a small glass capsule: the on-screen messages.
class GlassLabel final : public GlassPanel {
  Q_OBJECT

 public:
  explicit GlassLabel(QWidget* parent = nullptr);

  QString text() const { return text_; }
  void setText(const QString& text);
  void setMaximumTextWidth(int width);  // longer text is elided in the middle
  QSize sizeHint() const override;

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  QString text_;
  int maxTextWidth_ = 10000;
};

// Tells the video surface which parts of the picture lie under glass, so it can blur them.
// Follows panels inside the window as well as menus and dialogs, which are windows of their own.
class GlassTracker final : public QObject {
  Q_OBJECT

 public:
  // `surface` may be null (nothing to blur, e.g. in tests); `widget` is where it draws.
  GlassTracker(IVideoSurface* surface, QWidget* widget, QObject* parent = nullptr);

  void track(GlassPanel* panel);
  void track(QWidget* window, qreal radius);  // a menu or dialog
  void setEnabled(bool enabled);  // off while something opaque hides the picture
  void flush();  // tell the surface now, for a repaint that can't wait
  std::vector<GlassRegion> regions() const;

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void schedule();
  void update();

  struct Entry {
    QPointer<QWidget> panel;
    qreal radius;  // negative: ask the GlassPanel
  };
  IVideoSurface* surface_;
  QPointer<QWidget> widget_;
  std::vector<Entry> entries_;
  std::vector<GlassRegion> sent_;
  bool enabled_ = true;
  bool scheduled_ = false;
};

}  // namespace chobi
