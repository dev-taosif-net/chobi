// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QFont>
#include <QIcon>

class QApplication;
class QPainter;
class QRectF;
class QWidget;

// The dark look: colours, type and the few shapes every part of the window shares.
namespace chobi::theme {

inline constexpr QColor kAccent{0x2e, 0xdc, 0xcb};
inline constexpr QColor kOnAccent{0x06, 0x20, 0x1e};     // glyphs and text on the accent
inline constexpr QColor kAccentText{0x5b, 0xe6, 0xd8};   // accent-coloured text and glyphs
inline constexpr QColor kText{0xf1, 0xf5, 0xf8};
inline constexpr QColor kDimText{0xcb, 0xd6, 0xde};
inline constexpr QColor kSurface{0x11, 0x18, 0x20};      // solid chrome: title bar, plain dialogs
inline constexpr QColor kDanger{0xc4, 0x2b, 0x1c};
inline constexpr QColor kBarTint{16, 24, 32, 168};       // glass over the picture
inline constexpr QColor kPanelTint{18, 26, 35, 250};     // menus: text, often over things that are not blurred
inline constexpr QColor kDialogTint{18, 26, 35, 226};
inline constexpr QColor kInset{255, 255, 255, 20};       // a group inside a glass panel
inline constexpr QColor kHover{255, 255, 255, 36};
inline constexpr QColor kPressed{255, 255, 255, 56};
inline constexpr QColor kButton{255, 255, 255, 31};
inline constexpr QColor kLine{255, 255, 255, 41};
inline constexpr QColor kTrack{255, 255, 255, 82};
inline constexpr QColor kTrackOff{255, 255, 255, 41};
inline constexpr QColor kVeil{5, 9, 13, 115};

// Fonts, palette and widget style for the whole application. Call once, before any window.
void apply(QApplication& app);

// The UI font at `pixelSize`, with digits of equal width so running times don't jitter.
QFont font(int pixelSize, QFont::Weight weight = QFont::Normal);

// For the interface in Bangla: the bundled font has no Bangla letters. The one for subtitles does,
// which is installed next to Chobi; without it the system's fonts help out.
void loadBanglaFont();

// Dark native title bar where the system lets an application ask for one (Windows 10/11).
void darkenTitleBar(QWidget* window);

// A frosted panel's own part: tint, hairline edge and lit top. The blur underneath, where there
// is one, is drawn by the video surface (see GlassTracker).
void paintGlass(QPainter* painter, const QRectF& rect, qreal radius, const QColor& tint);

// The round accent button, and any other raised accent shape.
void paintAccent(QPainter* painter, const QRectF& rect, qreal radius, const QColor& color = kAccent);

// The Chobi logo, the same drawing as packaging/linux/*.svg. Square; `side` in painter units.
void paintLogo(QPainter* painter, const QPointF& topLeft, qreal side);
QIcon logoIcon();

}  // namespace chobi::theme
