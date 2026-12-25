// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/GlassBlur.h"

#include <algorithm>
#include <cmath>

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <QVector2D>
#include <QVector4D>

namespace chobi {
namespace {

constexpr qreal kSigma = 22;       // blur strength in logical pixels
constexpr qreal kShadowReach = 26;  // how far the shadow spreads
constexpr qreal kShadowDrop = 8;    // and how far it falls

// Plain GLSL 1.10 / ES 1.00, which every context Qt creates here accepts.
constexpr char kVertex[] = R"(
attribute vec2 corner;   // 0..1
uniform vec4 target;     // x, y, width, height in clip space
varying vec2 at;
void main() {
  at = corner;
  gl_Position = vec4(target.xy + corner * target.zw, 0.0, 1.0);
}
)";

// One direction of a Gaussian. Samples between texels, so 12 pairs reach 24 texels each way.
constexpr char kBlurFragment[] = R"(
#ifdef GL_ES
precision highp float;
#endif
uniform sampler2D source;
uniform vec2 stride;     // one texel along the blur's direction
uniform vec2 extent;     // the part of the texture in use
uniform vec2 last;       // centre of its last texel
uniform float sigma;     // in texels
varying vec2 at;
vec3 tap(vec2 p) { return texture2D(source, clamp(p, vec2(0.0), last)).rgb; }
void main() {
  vec2 p = at * extent;
  vec3 sum = tap(p);
  float total = 1.0;
  float k = -0.5 / (sigma * sigma);
  for (int i = 0; i < 12; ++i) {
    float a = float(i) * 2.0 + 1.0;
    float wa = exp(k * a * a);
    float wb = exp(k * (a + 1.0) * (a + 1.0));
    float w = wa + wb;
    vec2 d = stride * (a + wb / w);
    sum += w * (tap(p + d) + tap(p - d));
    total += 2.0 * w;
  }
  gl_FragColor = vec4(sum / total, 1.0);
}
)";

constexpr char kGlassFragment[] = R"(
#ifdef GL_ES
precision highp float;
#endif
uniform sampler2D source;
uniform vec4 region;     // texture offset and scale for this quad
uniform vec2 quad;       // quad size, device pixels
uniform vec2 halfSize;   // of the panel, whose centre is the quad's
uniform float radius;
uniform float reach;
uniform float drop;
varying vec2 at;
float box(vec2 p, float r) {
  vec2 q = abs(p) - halfSize + r;
  return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
void main() {
  vec2 p = (at - 0.5) * quad;
  float inside = clamp(0.5 - box(p, radius), 0.0, 1.0);
  float fall = clamp(1.0 - box(p + vec2(0.0, drop), radius) / reach, 0.0, 1.0);
  float shadow = 0.24 * fall * fall * (1.0 - inside);
  vec3 c = texture2D(source, region.xy + at * region.zw).rgb;
  float grey = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c = clamp(mix(vec3(grey), c, 1.6), 0.0, 1.0);
  // A trace of noise hides the steps 8-bit colour leaves in such smooth gradients.
  c += (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 160.0;
  gl_FragColor = vec4(c * inside, inside + shadow);
}
)";

std::unique_ptr<QOpenGLShaderProgram> program(const char* fragment) {
  auto p = std::make_unique<QOpenGLShaderProgram>();
  p->bindAttributeLocation("corner", 0);
  if (p->addShaderFromSourceCode(QOpenGLShader::Vertex, kVertex) &&
      p->addShaderFromSourceCode(QOpenGLShader::Fragment, fragment) && p->link()) {
    return p;
  }
  return nullptr;
}

}  // namespace

GlassBlur::GlassBlur() = default;
GlassBlur::~GlassBlur() = default;

bool GlassBlur::prepare() {
  if (tried_) return blur_ && glass_;
  tried_ = true;
  if (!QOpenGLFramebufferObject::hasOpenGLFramebufferBlit()) return false;
  blur_ = program(kBlurFragment);
  glass_ = program(kGlassFragment);
  if (!blur_ || !glass_ || !quad_.create()) {
    qWarning("chobi: no blur behind the controls: OpenGL shaders unavailable");
    blur_.reset();
    glass_.reset();
    return false;
  }
  constexpr float kCorners[] = {0, 0, 1, 0, 0, 1, 1, 1};
  quad_.bind();
  quad_.allocate(kCorners, sizeof kCorners);
  quad_.release();
  return true;
}

void GlassBlur::release() {
  buffers_.clear();
  blur_.reset();
  glass_.reset();
  quad_.destroy();
  tried_ = false;
}

QOpenGLFramebufferObject* GlassBlur::buffer(std::size_t index, const QSize& size) {
  if (buffers_.size() <= index) buffers_.resize(index + 1);
  std::unique_ptr<QOpenGLFramebufferObject>& b = buffers_[index];
  if (b && b->width() >= size.width() && b->height() >= size.height()) return b.get();
  const QSize grown = b ? size.expandedTo(b->size()) : size;
  b = std::make_unique<QOpenGLFramebufferObject>(grown);
  QOpenGLFunctions* gl = QOpenGLContext::currentContext()->functions();
  gl->glBindTexture(GL_TEXTURE_2D, b->texture());
  gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  gl->glBindTexture(GL_TEXTURE_2D, 0);
  return b.get();
}

void GlassBlur::apply(unsigned framebuffer, const QSize& size, qreal dpr,
                      const std::vector<GlassRegion>& regions) {
  if (regions.empty() || size.isEmpty() || !prepare()) return;

  // Everything below is in device pixels with OpenGL's origin, the bottom left corner.
  struct Panel {
    QRectF rect;
    qreal radius;
  };
  std::vector<Panel> panels;
  QRectF covered;
  for (const GlassRegion& r : regions) {
    const QRectF rect(r.rect.x() * dpr, size.height() - r.rect.bottom() * dpr,
                      r.rect.width() * dpr, r.rect.height() * dpr);
    panels.push_back({rect, r.radius * dpr});
    covered |= rect;
  }
  const qreal margin = 2 * kSigma * dpr;
  const QRect area = covered.adjusted(-margin, -margin, margin, margin)
                         .toAlignedRect()
                         .intersected(QRect(QPoint(0, 0), size));
  if (area.isEmpty()) return;

  auto* gl = QOpenGLContext::currentContext()->extraFunctions();
  gl->glDisable(GL_SCISSOR_TEST);
  gl->glDisable(GL_DEPTH_TEST);
  gl->glDisable(GL_CULL_FACE);
  gl->glDisable(GL_BLEND);

  // Halve the area two or three times; the blur needs few samples on the small copy.
  const int halvings = dpr < 1.5 ? 2 : 3;
  QSize small = area.size();
  unsigned from = framebuffer;
  QRect fromRect = area;
  for (int i = 0; i < halvings; ++i) {
    small = QSize((small.width() + 1) / 2, (small.height() + 1) / 2);
    QOpenGLFramebufferObject* to = buffer(static_cast<std::size_t>(i), small);
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
    gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to->handle());
    gl->glBlitFramebuffer(fromRect.left(), fromRect.top(), fromRect.left() + fromRect.width(),
                          fromRect.top() + fromRect.height(), 0, 0, small.width(), small.height(),
                          GL_COLOR_BUFFER_BIT, GL_LINEAR);
    from = to->handle();
    fromRect = QRect(QPoint(0, 0), small);
  }
  QOpenGLFramebufferObject* image = buffers_[static_cast<std::size_t>(halvings - 1)].get();
  QOpenGLFramebufferObject* other = buffer(static_cast<std::size_t>(halvings), small);

  gl->glActiveTexture(GL_TEXTURE0);
  quad_.bind();
  gl->glEnableVertexAttribArray(0);
  gl->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

  blur_->bind();
  blur_->setUniformValue("source", 0);
  blur_->setUniformValue("target", QVector4D(-1, -1, 2, 2));
  blur_->setUniformValue("sigma", static_cast<float>(kSigma * dpr / (1 << halvings)));
  gl->glViewport(0, 0, small.width(), small.height());
  for (const bool horizontal : {true, false}) {
    const auto w = static_cast<float>(image->width()), h = static_cast<float>(image->height());
    const auto sw = static_cast<float>(small.width()), sh = static_cast<float>(small.height());
    gl->glBindFramebuffer(GL_FRAMEBUFFER, other->handle());
    gl->glBindTexture(GL_TEXTURE_2D, image->texture());
    blur_->setUniformValue("stride", horizontal ? QVector2D(1 / w, 0) : QVector2D(0, 1 / h));
    blur_->setUniformValue("extent", QVector2D(sw / w, sh / h));
    blur_->setUniformValue("last", QVector2D((sw - 0.5f) / w, (sh - 0.5f) / h));
    gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    std::swap(image, other);
  }

  glass_->bind();
  glass_->setUniformValue("source", 0);
  glass_->setUniformValue("reach", static_cast<float>(kShadowReach * dpr));
  glass_->setUniformValue("drop", static_cast<float>(kShadowDrop * dpr));
  gl->glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
  gl->glViewport(0, 0, size.width(), size.height());
  gl->glBindTexture(GL_TEXTURE_2D, image->texture());
  gl->glEnable(GL_BLEND);
  gl->glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
  const qreal spread = (kShadowReach + kShadowDrop) * dpr;
  const qreal toTextureX = static_cast<qreal>(small.width()) / area.width() / image->width();
  const qreal toTextureY = static_cast<qreal>(small.height()) / area.height() / image->height();
  for (const Panel& panel : panels) {
    const QRectF q = panel.rect.adjusted(-spread, -spread, spread, spread);
    glass_->setUniformValue(
        "target", QVector4D(static_cast<float>(q.x() * 2 / size.width() - 1),
                            static_cast<float>(q.y() * 2 / size.height() - 1),
                            static_cast<float>(q.width() * 2 / size.width()),
                            static_cast<float>(q.height() * 2 / size.height())));
    glass_->setUniformValue("region",
                            QVector4D(static_cast<float>((q.x() - area.x()) * toTextureX),
                                      static_cast<float>((q.y() - area.y()) * toTextureY),
                                      static_cast<float>(q.width() * toTextureX),
                                      static_cast<float>(q.height() * toTextureY)));
    glass_->setUniformValue("quad", QVector2D(static_cast<float>(q.width()),
                                              static_cast<float>(q.height())));
    glass_->setUniformValue("halfSize", QVector2D(static_cast<float>(panel.rect.width() / 2),
                                                  static_cast<float>(panel.rect.height() / 2)));
    glass_->setUniformValue("radius", static_cast<float>(panel.radius));
    gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }

  // Leave the state as mpv and Qt expect to find it.
  gl->glDisable(GL_BLEND);
  gl->glBlendFunc(GL_ONE, GL_ZERO);
  gl->glDisableVertexAttribArray(0);
  gl->glBindTexture(GL_TEXTURE_2D, 0);
  glass_->release();
  quad_.release();
}

}  // namespace chobi
