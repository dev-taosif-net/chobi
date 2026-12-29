// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Theme.h"

#include <utility>

#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QStyleHints>
#include <QToolTip>
#include <QWidget>

#include "app/Style.h"
#ifndef Q_OS_WIN
#include "app/TitleBarColorLinux.h"
#endif

#ifdef Q_OS_WIN
#include <windows.h>

#include <dwmapi.h>
#endif

namespace chobi::theme {
namespace {

QString& family() {
  static QString name;  // empty: the bundled font could not be loaded, use the system's
  return name;
}

QPalette palette() {
  QPalette p;
  const QColor field(0x1b, 0x25, 0x30);
  p.setColor(QPalette::Window, kSurface);
  p.setColor(QPalette::WindowText, kText);
  p.setColor(QPalette::Base, field);
  p.setColor(QPalette::AlternateBase, QColor(0x21, 0x2d, 0x39));
  p.setColor(QPalette::Text, kText);
  p.setColor(QPalette::Button, QColor(0x2b, 0x39, 0x46));
  p.setColor(QPalette::ButtonText, kText);
  p.setColor(QPalette::BrightText, Qt::white);
  p.setColor(QPalette::PlaceholderText, QColor(kDimText.red(), kDimText.green(), kDimText.blue(), 150));
  p.setColor(QPalette::Highlight, kAccent);
  p.setColor(QPalette::HighlightedText, kOnAccent);
  p.setColor(QPalette::Link, kAccentText);
  p.setColor(QPalette::ToolTipBase, field);
  p.setColor(QPalette::ToolTipText, kText);
  p.setColor(QPalette::Light, QColor(0x3a, 0x4a, 0x59));
  p.setColor(QPalette::Midlight, QColor(0x31, 0x3f, 0x4d));
  p.setColor(QPalette::Mid, QColor(0x25, 0x31, 0x3d));
  p.setColor(QPalette::Dark, QColor(0x0b, 0x10, 0x16));
  p.setColor(QPalette::Shadow, Qt::black);
  const QColor off(kText.red(), kText.green(), kText.blue(), 105);
  for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
    p.setColor(QPalette::Disabled, role, off);
  }
  return p;
}

}  // namespace

void apply(QApplication& app) {
  for (const char* file : {"Geist-Regular", "Geist-Medium", "Geist-SemiBold"}) {
    const int id =
        QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/%1.ttf").arg(QLatin1String(file)));
    const QStringList families = QFontDatabase::applicationFontFamilies(id);
    if (family().isEmpty() && !families.isEmpty()) family() = families.first();
  }
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
  app.styleHints()->setColorScheme(Qt::ColorScheme::Dark);  // native dialogs and title bars
#endif
  app.setStyle(new Style);
  app.setPalette(palette());
  QToolTip::setPalette(palette());
  app.setFont(font(14));
  QToolTip::setFont(font(12));
  app.setWindowIcon(logoIcon());
}

QFont font(int pixelSize, QFont::Weight weight) {
  QFont f;
  // The others only count once they are loaded, and for letters the first one lacks. Both are the
  // same font: Windows may leave the weight out of its name.
  if (!family().isEmpty()) {
    f.setFamilies(
        {family(), QStringLiteral("Anek Bangla SemiBold"), QStringLiteral("Anek Bangla")});
  }
  f.setPixelSize(pixelSize);
  f.setWeight(weight);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
  f.setFeature(QFont::Tag("tnum"), 1);
#endif
  return f;
}

void loadBanglaFont() {
  static bool loaded = false;
  if (std::exchange(loaded, true)) return;
  const QString program = QCoreApplication::applicationDirPath();
  for (const char* folder : {"/fonts", "/../share/chobi/fonts"}) {
    const QString file =
        program + QLatin1String(folder) + QLatin1String("/AnekBangla-SemiBold.ttf");
    if (QFile::exists(file) && QFontDatabase::addApplicationFont(file) >= 0) return;
  }
}

void darkenTitleBar(QWidget* window) {
#ifdef Q_OS_WIN
  const HWND hwnd = reinterpret_cast<HWND>(window->winId());
  // Attribute numbers from dwmapi.h; older SDK headers lack them, older Windows ignores them.
  constexpr DWORD kUseImmersiveDarkMode = 20, kCaptionColor = 35;
  const BOOL dark = TRUE;
  DwmSetWindowAttribute(hwnd, kUseImmersiveDarkMode, &dark, sizeof dark);
  const COLORREF caption = RGB(kSurface.red(), kSurface.green(), kSurface.blue());
  DwmSetWindowAttribute(hwnd, kCaptionColor, &caption, sizeof caption);
#else
  darkenQtTitleBar(window->windowHandle());
#endif
}

void paintGlass(QPainter* p, const QRectF& rect, qreal radius, const QColor& tint) {
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  p->setPen(Qt::NoPen);
  p->setBrush(tint);
  p->drawRoundedRect(rect, radius, radius);
  // Light falls from above: the edge is brightest at the top.
  QLinearGradient edge(rect.topLeft(), rect.bottomLeft());
  edge.setColorAt(0, QColor(255, 255, 255, 92));
  edge.setColorAt(qMin(1.0, 14.0 / qMax(1.0, rect.height())), QColor(255, 255, 255, 48));
  edge.setColorAt(1, QColor(255, 255, 255, 38));
  p->setPen(QPen(QBrush(edge), 1));
  p->setBrush(Qt::NoBrush);
  p->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius - 0.5, radius - 0.5);
  p->restore();
}

void paintAccent(QPainter* p, const QRectF& rect, qreal radius, const QColor& color) {
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  p->setPen(Qt::NoPen);
  p->setBrush(color);
  p->drawRoundedRect(rect, radius, radius);
  QLinearGradient shine(rect.topLeft(), rect.bottomLeft());
  shine.setColorAt(0, QColor(255, 255, 255, 120));
  shine.setColorAt(0.35, QColor(255, 255, 255, 0));
  p->setPen(QPen(QBrush(shine), 1));
  p->setBrush(Qt::NoBrush);
  p->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius - 0.5, radius - 0.5);
  p->restore();
}

void paintLogo(QPainter* p, const QPointF& topLeft, qreal side) {
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  p->translate(topLeft);
  p->scale(side / 128, side / 128);
  // Small sizes get a heavier frame, or it blurs into the background.
  const bool small = side <= 32;
  const qreal stroke = small ? 11 : 6;
  const QRectF screen = small ? QRectF(6, 12, 116, 104) : QRectF(8, 16, 112, 96);
  p->setPen(QPen(QColor(0x0e, 0xa5, 0xa4), stroke));
  p->setBrush(QColor(0x1f, 0x29, 0x37));
  p->drawRoundedRect(screen, 20, 20);
  QPainterPath play;
  play.moveTo(52, small ? 38 : 41);
  play.lineTo(small ? 92 : 90, 64);
  play.lineTo(52, small ? 90 : 87);
  play.closeSubpath();
  const QColor amber(0xf5, 0x9e, 0x0b);
  p->setPen(QPen(amber, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p->setBrush(amber);
  p->drawPath(play);
  p->restore();
}

QIcon logoIcon() {
  QIcon icon;
  for (int side : {16, 20, 24, 32, 40, 48, 64, 128, 256}) {
    QPixmap pixmap(side, side);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    paintLogo(&painter, {0, 0}, side);
    painter.end();
    icon.addPixmap(pixmap);
  }
  return icon;
}

}  // namespace chobi::theme
