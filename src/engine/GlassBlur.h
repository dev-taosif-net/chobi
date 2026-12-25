// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <vector>

#include <QOpenGLBuffer>
#include <QSize>

#include "engine/IVideoSurface.h"

class QOpenGLFramebufferObject;
class QOpenGLShaderProgram;

namespace chobi {

// Frosts parts of a finished OpenGL frame: a strong blur inside each region and a soft shadow
// around it. Works on a reduced copy of only the area involved, so it is cheap at any video size.
// All calls need the frame's context current.
class GlassBlur {
 public:
  GlassBlur();
  ~GlassBlur();

  // `framebuffer` holds the frame, `size` in device pixels; regions are in logical pixels.
  // Does nothing where OpenGL lacks what it needs.
  void apply(unsigned framebuffer, const QSize& size, qreal devicePixelRatio,
             const std::vector<GlassRegion>& regions);
  void release();

 private:
  bool prepare();
  QOpenGLFramebufferObject* buffer(std::size_t index, const QSize& size);

  bool tried_ = false;
  std::unique_ptr<QOpenGLShaderProgram> blur_;
  std::unique_ptr<QOpenGLShaderProgram> glass_;
  QOpenGLBuffer quad_{QOpenGLBuffer::VertexBuffer};
  std::vector<std::unique_ptr<QOpenGLFramebufferObject>> buffers_;
};

}  // namespace chobi
