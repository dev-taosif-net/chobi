// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/GlassMenu.h"

#include <utility>

#include <QCoreApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QToolButton>
#include <QWindow>

#include "app/Icons.h"
#include "app/MenuDismissal.h"
#include "app/Theme.h"

namespace chobi {
namespace {

constexpr int kTileHeight = 76;
constexpr int kTileGap = 6;
constexpr int kReopenGuardMs = 80;
constexpr int kStepperHeight = 40;
constexpr int kItemTextLeft = 38;  // where Style draws the text of ordinary items

}  // namespace

GlassMenu::GlassMenu(QWidget* parent) : QMenu(parent) { init(); }

GlassMenu::GlassMenu(const QString& title, QWidget* parent) : QMenu(title, parent) { init(); }

void GlassMenu::init() {
  setWindowFlags(windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
  setAttribute(Qt::WA_TranslucentBackground);
  setFont(theme::font(14));
}

void GlassMenu::popupAbove(const QRect& anchor, int gap) {
  emit aboutToShow();  // fills menus that are built on demand, so their size is known
  const QSize size = sizeHint();
  QPoint pos(anchor.center().x() - size.width() / 2, anchor.top() - gap - size.height());
  if (const QScreen* screen = QGuiApplication::screenAt(anchor.center())) {
    const QRect area = screen->availableGeometry();
    pos.setX(qBound(area.left(), pos.x(), qMax(area.left(), area.right() + 1 - size.width())));
    if (pos.y() < area.top()) pos.setY(anchor.bottom() + 1 + gap);
  }
  popup(pos);
}

void GlassMenu::fitInto(int height) {
  const auto setCompact = [this](bool compact) {
    if (property("compact").toBool() == compact) return;
    setProperty("compact", compact);  // read by Style
    QEvent changed(QEvent::StyleChange);
    QCoreApplication::sendEvent(this, &changed);  // or the menu keeps the old sizes
  };
  setCompact(false);
  setCompact(sizeHint().height() > height);
}

bool GlassMenu::justClosed() const {
  return closed_.isValid() && closed_.elapsed() < kReopenGuardMs;
}

void GlassMenu::showEvent(QShowEvent* event) {
  QMenu::showEvent(event);
  closeOnUnseenClicks(this);
  // On Wayland a submenu must belong to the menu it opens from. Before 6.10, Qt takes the main
  // window. The control bar opens the same menus, and then the main window is right.
  static const bool wayland =
      QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
  if (!wayland || !windowHandle() || !parentWidget()) return;
  const QWidget* opener = parentWidget()->window();
  for (const QObject* object : menuAction()->associatedObjects()) {
    const auto* menu = qobject_cast<const QMenu*>(object);
    if (menu && menu->isVisible()) opener = menu;
  }
  windowHandle()->setTransientParent(opener->windowHandle());
}

void GlassMenu::hideEvent(QHideEvent* event) {
  closed_.start();
  QMenu::hideEvent(event);
}

void GlassMenu::paintEvent(QPaintEvent* event) {
  {
    QPainter painter(this);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(rect(), Qt::transparent);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    theme::paintGlass(&painter, rect(), kRadius, theme::kPanelTint);
    QRect card;
    for (QAction* action : actions()) {
      if (action->menu() && action->isVisible()) card |= actionGeometry(action);
    }
    if (!card.isEmpty()) {
      painter.setRenderHint(QPainter::Antialiasing);
      painter.setPen(QPen(theme::kLine, 1));
      painter.setBrush(theme::kInset);
      painter.drawRoundedRect(QRectF(card).adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
    }
  }
  QMenu::paintEvent(event);
}

MenuTiles::MenuTiles(std::vector<Tile> tiles, QWidget* parent)
    : QWidget(parent), tiles_(std::move(tiles)) {
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);  // lets the menu's arrow keys come here
}

QSize MenuTiles::sizeHint() const {
  const QFontMetrics label(theme::font(14, QFont::Medium)), shortcut(theme::font(12));
  int widest = 0;
  for (const Tile& t : tiles_) {
    widest = qMax(widest, label.horizontalAdvance(t.label) + 14 +
                              shortcut.horizontalAdvance(t.shortcut) + 26);
  }
  widest = qMax(widest, 116);
  const int n = static_cast<int>(tiles_.size());
  return {widest * n + kTileGap * (n - 1), kTileHeight + kTileGap};
}

QRect MenuTiles::tileRect(int index) const {
  const int n = static_cast<int>(tiles_.size());
  const int w = (width() - kTileGap * (n - 1)) / n;
  return {index * (w + kTileGap), 0, w, kTileHeight};
}

int MenuTiles::tileAt(const QPoint& pos) const {
  for (int i = 0; i < static_cast<int>(tiles_.size()); ++i) {
    if (tileRect(i).contains(pos)) return i;
  }
  return -1;
}

void MenuTiles::setCurrent(int index) {
  if (index == current_) return;
  current_ = index;
  update();
}

void MenuTiles::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  for (int i = 0; i < static_cast<int>(tiles_.size()); ++i) {
    const Tile& t = tiles_[static_cast<std::size_t>(i)];
    const QRect r = tileRect(i);
    p.setPen(QPen(theme::kLine, 1));
    p.setBrush(i == pressed_ ? theme::kPressed : i == current_ ? theme::kHover : theme::kInset);
    p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
    t.icon.paint(&p, QRect(r.x() + 12, r.y() + 12, 22, 22));
    const QRect text(r.x() + 13, r.bottom() - 32, r.width() - 26, 24);
    p.setFont(theme::font(14, QFont::Medium));
    p.setPen(theme::kText);
    p.drawText(text, Qt::AlignLeft | Qt::AlignVCenter, t.label);
    p.setFont(theme::font(12));
    p.setPen(theme::kDimText);
    p.drawText(text, Qt::AlignRight | Qt::AlignVCenter, t.shortcut);
  }
}

void MenuTiles::mouseMoveEvent(QMouseEvent* event) {
  setCurrent(tileAt(event->position().toPoint()));
  event->ignore();  // the menu follows the mouse too, e.g. to close an open submenu
}

void MenuTiles::mousePressEvent(QMouseEvent* event) {
  pressed_ = event->button() == Qt::LeftButton ? tileAt(event->position().toPoint()) : -1;
  update();
}

void MenuTiles::mouseReleaseEvent(QMouseEvent* event) {
  const int pressed = std::exchange(pressed_, -1);
  update();
  if (pressed >= 0 && pressed == tileAt(event->position().toPoint())) emit triggered(pressed);
}

void MenuTiles::leaveEvent(QEvent*) { setCurrent(-1); }

void MenuTiles::focusInEvent(QFocusEvent*) {
  if (current_ < 0) setCurrent(0);
}

void MenuTiles::focusOutEvent(QFocusEvent*) { setCurrent(-1); }

void MenuTiles::keyPressEvent(QKeyEvent* event) {
  const int n = static_cast<int>(tiles_.size());
  switch (event->key()) {
    case Qt::Key_Left: setCurrent(qMax(0, current_ - 1)); return;
    case Qt::Key_Right: setCurrent(qMin(n - 1, current_ + 1)); return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
      if (current_ >= 0) emit triggered(current_);
      return;
    default: event->ignore();  // up, down and Esc belong to the menu
  }
}

MenuStepper::MenuStepper(const QString& label, const QString& lessTip, const QString& moreTip,
                         const QString& widest, QWidget* parent)
    : QWidget(parent) {
  setFocusPolicy(Qt::StrongFocus);  // lets the menu's arrow keys come here
  const auto button = [this](Glyph glyph, const QString& tip) {
    auto* b = new QToolButton(this);
    b->setProperty("round", true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setIcon(glyphIcon(glyph, theme::kText));
    b->setIconSize({16, 16});
    b->setFixedSize(28, 28);
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    return b;
  };
  QToolButton* less = button(Glyph::Minus, lessTip);
  QToolButton* more = button(Glyph::Plus, moreTip);
  reset_ = button(Glyph::Reset, tr("Back to normal"));
  auto* name = new QLabel(label, this);
  name->setFont(theme::font(14));
  value_ = new QLabel(this);
  value_->setFont(theme::font(13));
  value_->setAlignment(Qt::AlignCenter);
  value_->setFixedWidth(QFontMetrics(value_->font()).horizontalAdvance(widest) + 4);

  auto* row = new QHBoxLayout(this);
  row->setContentsMargins(kItemTextLeft, 0, 6, 0);
  row->setSpacing(2);
  row->addWidget(name);
  row->addStretch();
  row->addSpacing(14);
  row->addWidget(less);
  row->addWidget(value_);
  row->addWidget(more);
  row->addWidget(reset_);
  setFixedHeight(kStepperHeight);
  // The menu follows the mouse over the row too, to highlight it and close an open submenu.
  setMouseTracking(true);
  for (QWidget* w : findChildren<QWidget*>()) w->setMouseTracking(true);

  for (const auto& [b, direction] : {std::pair{less, -1}, std::pair{more, 1}}) {
    b->setAutoRepeat(true);
    connect(b, &QToolButton::clicked, this, [this, step = direction] { emit stepped(step); });
  }
  connect(reset_, &QToolButton::clicked, this, &MenuStepper::resetRequested);
}

void MenuStepper::setValue(const QString& text, bool normal) {
  value_->setText(text);
  reset_->setEnabled(!normal);
}

QString MenuStepper::value() const { return value_->text(); }

void MenuStepper::paintEvent(QPaintEvent*) {
  if (!hasFocus()) return;
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  p.setBrush(theme::kHover);
  p.drawRoundedRect(rect(), 10, 10);
}

void MenuStepper::focusInEvent(QFocusEvent*) { update(); }

void MenuStepper::focusOutEvent(QFocusEvent*) { update(); }

void MenuStepper::keyPressEvent(QKeyEvent* event) {
  switch (event->key()) {
    case Qt::Key_Left: emit stepped(-1); return;
    case Qt::Key_Right: emit stepped(1); return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
      if (reset_->isEnabled()) emit resetRequested();
      return;
    default: event->ignore();  // up, down and Esc belong to the menu
  }
}

}  // namespace chobi
