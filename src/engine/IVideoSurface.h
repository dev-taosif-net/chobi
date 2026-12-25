// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include <QRectF>
#include <QSize>
#include <QString>

class QWidget;

namespace chobi {

// A frosted-glass panel lying over the picture, in the surface's logical coordinates.
struct GlassRegion {
  QRectF rect;
  qreal radius = 0;

  bool operator==(const GlassRegion& o) const { return rect == o.rect && radius == o.radius; }
};

// Where video pixels go. Today: OpenGL render API (Linux, Windows). Planned: a D3D11
// render-API surface on Windows once mpv 0.42 ships, and a native-window (wid) fallback.
// The main window only ever sees a QWidget, so swapping backends is a construction detail.
class IVideoSurface {
 public:
  virtual ~IVideoSurface() = default;
  virtual QWidget* widget() = 0;
  virtual QString backendName() const = 0;
  // Blurs the picture under these panels. Optional: panels stay readable without it.
  virtual void setGlassRegions(std::vector<GlassRegion> regions) { (void)regions; }
  // For an animation: shows the picture in the top left corner, at `size` (logical), by scaling
  // what is drawn for the whole surface; drawing it anew at another size every frame is slow.
  // New video frames then show with the next change of size, not by themselves. Invalid: normal.
  virtual void setPictureSize(const QSize& size) { (void)size; }
};

}  // namespace chobi
