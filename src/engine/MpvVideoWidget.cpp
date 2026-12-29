// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/MpvVideoWidget.h"

#include <mpv/render_gl.h>

#include <string_view>
#include <vector>

#include <QGuiApplication>
#include <QMetaObject>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QWindow>
#include <QtGui/qguiapplication_platform.h>

#include "core/PictureFit.h"
#include "core/Track.h"
#include "engine/MpvEngine.h"

namespace chobi {
namespace {

void* getProcAddress(void*, const char* name) {
  QOpenGLContext* ctx = QOpenGLContext::currentContext();
  return ctx ? reinterpret_cast<void*>(ctx->getProcAddress(name)) : nullptr;
}

// By the name OpenGL gives its renderer.
bool drawnByProcessor(std::string_view renderer) {
  for (std::string_view name : {"llvmpipe", "softpipe", "SwiftShader", "GDI Generic",
                                "Microsoft Basic Render Driver"}) {
    if (renderer.find(name) != std::string_view::npos) return true;
  }
  return false;
}

}  // namespace

MpvVideoWidget::MpvVideoWidget(MpvEngine* engine, QWidget* parent)
    : QOpenGLWidget(parent), engine_(engine) {
  setFocusPolicy(Qt::NoFocus);
  setMouseTracking(true);
  connect(this, &QOpenGLWidget::frameSwapped, this, [this] {
    if (render_) mpv_render_context_report_swap(render_);
  });
}

MpvVideoWidget::~MpvVideoWidget() { destroyRenderContext(); }

void MpvVideoWidget::initializeGL() {
  if (render_ || !engine_ || !engine_->handle()) return;

  // Without a graphics card (virtual machines, missing drivers) the processor draws. mpv's usual
  // filters are slow there, and with Mesa's llvmpipe the picture often stays black.
  const auto* renderer =
      reinterpret_cast<const char*>(context()->functions()->glGetString(GL_RENDERER));
  if (renderer && drawnByProcessor(renderer)) {
    for (const char* filter : {"scale", "cscale", "dscale"}) {
      mpv_set_property_string(engine_->handle(), filter, "bilinear");
    }
  }

  mpv_opengl_init_params glInit{&getProcAddress, nullptr};
  int advancedControl = 1;
  std::vector<mpv_render_param> params = {
      {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
      {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
      {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advancedControl},
  };
  // VA-API interop needs the native display the GL context lives on.
#if QT_CONFIG(wayland)
  if (auto* wl = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()) {
    params.push_back({MPV_RENDER_PARAM_WL_DISPLAY, wl->display()});
  }
#endif
#if QT_CONFIG(xcb)
  if (auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>()) {
    params.push_back({MPV_RENDER_PARAM_X11_DISPLAY, x11->display()});
  }
#endif
  params.push_back({MPV_RENDER_PARAM_INVALID, nullptr});

  if (mpv_render_context_create(&render_, engine_->handle(), params.data()) < 0) {
    render_ = nullptr;
    qWarning("chobi: mpv_render_context_create failed; video output disabled");
    return;
  }

  mpv_render_context_set_update_callback(
      render_,
      [](void* ctx) {
        // mpv thread: never render here, just schedule one update on the GUI thread.
        auto* self = static_cast<MpvVideoWidget*>(ctx);
        if (!self->updatePending_.exchange(true)) {
          QMetaObject::invokeMethod(self, [self] { self->onMpvUpdate(); }, Qt::QueuedConnection);
        }
      },
      this);

  connect(context(), &QOpenGLContext::aboutToBeDestroyed, this,
          &MpvVideoWidget::destroyRenderContext, Qt::DirectConnection);
}

void MpvVideoWidget::onMpvUpdate() {
  updatePending_.store(false);
  if (!render_) return;

  makeCurrent();
  const std::uint64_t flags = mpv_render_context_update(render_);
  if (flags & MPV_RENDER_UPDATE_FRAME) {
    const QWindow* handle = window()->windowHandle();
    if (isVisible() && !window()->isMinimized() && handle && handle->isExposed()) {
      if (!pictureSize_.isValid()) update();
    } else {
      // Qt paints nothing while the window is hidden, minimized or unexposed (Wayland: fully
      // covered, another workspace). Consume the frame and report it presented, or mpv's VO
      // waits 200 ms per frame for a swap that never comes: video drops to 5 fps and each
      // seek stalls for 200-400 ms.
      int skip = 1;
      mpv_render_param params[] = {{MPV_RENDER_PARAM_SKIP_RENDERING, &skip},
                                   {MPV_RENDER_PARAM_INVALID, nullptr}};
      mpv_render_context_render(render_, params);
      mpv_render_context_report_swap(render_);
    }
  }
  doneCurrent();
}

void MpvVideoWidget::paintGL() {
  if (!render_) return;
  const qreal dpr = devicePixelRatioF();
  const QSize size(qRound(width() * dpr), qRound(height() * dpr));
  if (pictureSize_.isValid()) {
    renderScaled(size, (QSizeF(pictureSize_) * dpr).toSize());
  } else {
    renderVideo(defaultFramebufferObject(), size);
  }
  glass_.apply(defaultFramebufferObject(), size, dpr, glassRegions_);
  emit framePainted();
}

void MpvVideoWidget::renderVideo(unsigned framebuffer, const QSize& size) {
  mpv_opengl_fbo fbo{static_cast<int>(framebuffer), size.width(), size.height(), 0};
  int flipY = 1;
  int blockForTargetTime = 0;  // never sleep on the GUI thread
  mpv_render_param params[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
                               {MPV_RENDER_PARAM_FLIP_Y, &flipY},
                               {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &blockForTargetTime},
                               {MPV_RENDER_PARAM_INVALID, nullptr}};
  mpv_render_context_render(render_, params);
}

void MpvVideoWidget::renderScaled(const QSize& full, const QSize& picture) {
  if (!unscaled_ || unscaled_->size() != full) {
    unscaled_ = std::make_unique<QOpenGLFramebufferObject>(full);
  }
  renderVideo(unscaled_->handle(), full);

  // Scale so that the video, not the black around it, gets the place it has at this size.
  const core::PlaybackState& state = engine_->state();
  const bool fill = state.fillScreen && core::showsVideo(engine_->tracks());  // never a cover
  const double scale =
      core::standInScale({engine_->videoAspect(), fill, state.zoom}, full.width(),
                         full.height(), picture.width(), picture.height());
  const int w = qRound(full.width() * scale), h = qRound(full.height() * scale);
  const int x = (picture.width() - w) / 2;
  const int y = full.height() - (picture.height() + h) / 2;  // from the bottom, as OpenGL counts
  auto* gl = context()->extraFunctions();
  gl->glDisable(GL_SCISSOR_TEST);
  gl->glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
  gl->glClearColor(0, 0, 0, 1);
  gl->glClear(GL_COLOR_BUFFER_BIT);
  gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, unscaled_->handle());
  gl->glBlitFramebuffer(0, 0, full.width(), full.height(), x, y, x + w, y + h,
                        GL_COLOR_BUFFER_BIT, GL_LINEAR);
  gl->glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
}

void MpvVideoWidget::setPictureSize(const QSize& size) {
  if (size == pictureSize_ || !QOpenGLFramebufferObject::hasOpenGLFramebufferBlit()) return;
  pictureSize_ = size;
  if (!size.isValid() && unscaled_) {
    makeCurrent();
    unscaled_.reset();
    doneCurrent();
  }
  update();
}

void MpvVideoWidget::setGlassRegions(std::vector<GlassRegion> regions) {
  if (regions == glassRegions_) return;
  glassRegions_ = std::move(regions);
  update();
}

void MpvVideoWidget::destroyRenderContext() {
  if (!render_) return;
  makeCurrent();
  glass_.release();
  unscaled_.reset();
  mpv_render_context_set_update_callback(render_, nullptr, nullptr);
  mpv_render_context_free(render_);
  render_ = nullptr;
  doneCurrent();
}

}  // namespace chobi
