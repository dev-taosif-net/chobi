// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/MenuDismissal.h"

#include <unistd.h>

#include <cstdint>
#include <utility>

#include <QApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QMenu>
#include <QTimer>
#include <QWindow>
#include <wayland-client-protocol.h>

namespace chobi {
namespace {

// Long enough for Qt to deliver a click it does tell about, too short to notice.
constexpr int kDeliveryMs = 50;

// Listens to the mouse, the touch screen and the keyboard next to Qt.
class UnseenClicks final : public QObject {
 public:
  UnseenClicks(QMenu* menu, const QNativeInterface::QWaylandApplication& wayland) : QObject(menu) {
    wait_.setSingleShot(true);
    wait_.setInterval(kDeliveryMs);
    connect(&wait_, &QTimer::timeout, this, [this] {
      if (!std::exchange(delivered_, false)) closeMenus();
    });
    qApp->installEventFilter(this);
    // Asking for a device the seat never had is an error that ends the program. Those Qt has, exist.
    wl_seat* seat = wayland.seat();
    if (!seat) return;
    if (wayland.pointer() && (pointer_ = wl_seat_get_pointer(seat))) {
      wl_pointer_add_listener(pointer_, &kPointer, this);
    }
    if (wayland.touch() && (touch_ = wl_seat_get_touch(seat))) {
      wl_touch_add_listener(touch_, &kTouch, this);
    }
    if (wayland.keyboard() && (keyboard_ = wl_seat_get_keyboard(seat))) {
      wl_keyboard_add_listener(keyboard_, &kKeyboard, this);
    }
  }

  ~UnseenClicks() override {
    constexpr std::uint32_t kReleaseSince = 3;
    if (pointer_) {
      wl_pointer_get_version(pointer_) >= kReleaseSince ? wl_pointer_release(pointer_)
                                                        : wl_pointer_destroy(pointer_);
    }
    if (touch_) {
      wl_touch_get_version(touch_) >= kReleaseSince ? wl_touch_release(touch_)
                                                    : wl_touch_destroy(touch_);
    }
    if (keyboard_) {
      wl_keyboard_get_version(keyboard_) >= kReleaseSince ? wl_keyboard_release(keyboard_)
                                                          : wl_keyboard_destroy(keyboard_);
    }
  }

 protected:
  bool eventFilter(QObject* target, QEvent* event) override {
    switch (event->type()) {
      case QEvent::MouseButtonPress:
      case QEvent::MouseButtonDblClick:
      case QEvent::TouchBegin:
      case QEvent::TouchUpdate:  // another finger
      case QEvent::TabletPress:
        if (target->isWindowType()) delivered_ = true;
        break;
      default: break;
    }
    return false;
  }

 private:
  static UnseenClicks* self(void* data) { return static_cast<UnseenClicks*>(data); }

  void pressed() { wait_.start(); }

  void keyboardLeft(const wl_surface* surface) { leftSurface_ = surface; }

  // The desktop took the keyboard and gave it back to the same menu: somebody clicked on something
  // of the desktop's own. When another menu opens or closes, the keyboard goes to that one.
  void keyboardEntered(const wl_surface* surface) {
    if (surface && surface == leftSurface_) {
      QMetaObject::invokeMethod(this, [this] { closeMenus(); }, Qt::QueuedConnection);
    }
    leftSurface_ = nullptr;
  }

  void closeMenus() {
    while (QWidget* menu = QApplication::activePopupWidget()) {
      if (!menu->close() || menu == QApplication::activePopupWidget()) break;
    }
  }

  // libwayland ends the program for an event without a function, so all have one.
  static constexpr wl_pointer_listener kPointer = {
      [](void*, wl_pointer*, std::uint32_t, wl_surface*, wl_fixed_t, wl_fixed_t) {},
      [](void*, wl_pointer*, std::uint32_t, wl_surface*) {},
      [](void*, wl_pointer*, std::uint32_t, wl_fixed_t, wl_fixed_t) {},
      [](void* data, wl_pointer*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t state) {
        if (state == WL_POINTER_BUTTON_STATE_PRESSED) self(data)->pressed();
      },
      [](void*, wl_pointer*, std::uint32_t, std::uint32_t, wl_fixed_t) {},
      [](void*, wl_pointer*) {},
      [](void*, wl_pointer*, std::uint32_t) {},
      [](void*, wl_pointer*, std::uint32_t, std::uint32_t) {},
      [](void*, wl_pointer*, std::uint32_t, std::int32_t) {},
      [](void*, wl_pointer*, std::uint32_t, std::int32_t) {},
      [](void*, wl_pointer*, std::uint32_t, std::uint32_t) {},
  };
  static constexpr wl_touch_listener kTouch = {
      [](void* data, wl_touch*, std::uint32_t, std::uint32_t, wl_surface*, std::int32_t, wl_fixed_t,
         wl_fixed_t) { self(data)->pressed(); },
      [](void*, wl_touch*, std::uint32_t, std::uint32_t, std::int32_t) {},
      [](void*, wl_touch*, std::uint32_t, std::int32_t, wl_fixed_t, wl_fixed_t) {},
      [](void*, wl_touch*) {},
      [](void*, wl_touch*) {},
      [](void*, wl_touch*, std::int32_t, wl_fixed_t, wl_fixed_t) {},
      [](void*, wl_touch*, std::int32_t, wl_fixed_t) {},
  };
  static constexpr wl_keyboard_listener kKeyboard = {
      [](void*, wl_keyboard*, std::uint32_t, std::int32_t fd, std::uint32_t) { ::close(fd); },
      [](void* data, wl_keyboard*, std::uint32_t, wl_surface* surface, wl_array*) {
        self(data)->keyboardEntered(surface);
      },
      [](void* data, wl_keyboard*, std::uint32_t, wl_surface* surface) {
        self(data)->keyboardLeft(surface);
      },
      [](void*, wl_keyboard*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) {},
      [](void*, wl_keyboard*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t,
         std::uint32_t) {},
      [](void*, wl_keyboard*, std::int32_t, std::int32_t) {},
  };

  wl_pointer* pointer_ = nullptr;
  wl_touch* touch_ = nullptr;
  wl_keyboard* keyboard_ = nullptr;
  const wl_surface* leftSurface_ = nullptr;  // only compared
  bool delivered_ = false;                   // Qt told about the click
  QTimer wait_;
};

}  // namespace

void closeOnUnseenClicks(QMenu* menu) {
  const auto* wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
  if (!wayland) return;
  auto* clicks = new UnseenClicks(menu, *wayland);
  QObject::connect(menu, &QMenu::aboutToHide, clicks, &QObject::deleteLater);
}

}  // namespace chobi
