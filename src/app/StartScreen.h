// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractButton>
#include <QRect>

class QPainter;

namespace chobi {

// "Open video" on the start screen. Large and lit under the pictures, or small in the heading of
// "Continue watching". Never takes keyboard focus, so the shortcuts keep working.
class OpenButton final : public QAbstractButton {
  Q_OBJECT

 public:
  explicit OpenButton(QWidget* parent = nullptr);

  QSize sizeFor(bool compact) const;
  void setCompact(bool compact);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void changeEvent(QEvent* event) override;

 private:
  void retranslate();
  bool compact_ = false;
};

// Where the parts of the start screen go. What there is no room for is empty.
struct StartLayout {
  QRect space;  // everything lies in here
  QRect list, picture, button, hint;
  bool compactButton = false;  // in the heading of the list

  bool operator==(const StartLayout& o) const {
    return space == o.space && list == o.list && picture == o.picture && button == o.button &&
           hint == o.hint && compactButton == o.compactButton;
  }
};

// The width the list of unfinished videos may have in a space this wide.
int startListWidth(int width);
StartLayout layoutStart(const QRect& space, const QSize& list, const OpenButton& button);

// Three framed pictures; the boat in front carries a play mark for a sail. While a file is held
// over the window (`waiting`) they make way for an empty frame. Fills `rect`, which should have
// the shape kPictureShape.
inline constexpr QSize kPictureShape(400, 250);
inline constexpr int kMaxPictureHeight = 340;
void paintPictures(QPainter* painter, const QRectF& rect, bool waiting);

}  // namespace chobi
