// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ContinueList.h"

#include <algorithm>
#include <cstddef>

#include <QAbstractButton>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QTextDocument>
#include <QToolButton>

#include "app/Icons.h"
#include "app/Theme.h"
#include "core/TimeFormat.h"

namespace chobi {
namespace {

constexpr int kRow = 44;
constexpr int kEdge = 6;
constexpr int kHeading = 36;
constexpr int kMaxWidth = 560;
constexpr int kMinWidth = 240;
constexpr int kTextLeft = 14;
constexpr int kForget = 30;

// A double-click counts as one click: by the second one, another row may have moved up here.
class ForgetButton final : public QToolButton {
 public:
  using QToolButton::QToolButton;

 protected:
  void mouseDoubleClickEvent(QMouseEvent* event) override { event->accept(); }
};

}  // namespace

class ContinueList::Row final : public QAbstractButton {
 public:
  explicit Row(QWidget* parent) : QAbstractButton(parent), forget(new ForgetButton(this)) {
    setObjectName(QStringLiteral("continueRow"));
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover);
    setFont(theme::font(14, QFont::Medium));
    forget->setObjectName(QStringLiteral("continueForget"));
    forget->setFocusPolicy(Qt::NoFocus);
    forget->setProperty("round", true);
    forget->setIcon(glyphIcon(Glyph::Close, theme::kDimText));
    forget->setIconSize({16, 16});
  }

  void setVideo(const Entry& video) {
    entry = video;
    const QFileInfo file(QString::fromStdString(video.path));
    name_ = file.completeBaseName();
    left_.clear();
    if (video.duration > 0) {
      left_ = ContinueList::tr("%1 left").arg(QString::fromStdString(
          core::formatTime(std::max(0.0, video.duration - video.position))));
    }
    setAccessibleName(left_.isEmpty() ? name_ : name_ + QStringLiteral(", ") + left_);
    forget->setToolTip(ContinueList::tr("Remove and forget the position"));
    forget->setAccessibleName(ContinueList::tr("Forget %1").arg(name_));
    const QString where = file.fileName();
    setToolTip(Qt::mightBeRichText(where) ? Qt::convertFromPlainText(where) : where);
    update();
  }

  Entry entry;
  QToolButton* forget;

 protected:
  void resizeEvent(QResizeEvent*) override {
    forget->setGeometry(width() - kForget - 6, (height() - kForget) / 2, kForget, kForget);
  }

  void mouseDoubleClickEvent(QMouseEvent* event) override { event->accept(); }

  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    if (isDown() || underMouse()) {
      p.setBrush(isDown() ? theme::kPressed : theme::kHover);
      p.drawRoundedRect(rect().adjusted(0, 1, 0, -1), 12, 12);
    }

    const bool known = entry.duration > 0;
    constexpr int kFlags = Qt::AlignVCenter | Qt::TextSingleLine;
    QRect line(kTextLeft, 0, forget->x() - 10 - kTextLeft, height());
    const QRectF track(line.x(), height() - 11, line.width(), 3);
    if (known) line.setBottom(height() - 11);
    p.setFont(theme::font(13));
    p.setPen(theme::kDimText);
    p.drawText(line, kFlags | Qt::AlignRight, left_);
    if (known) line.setRight(line.right() - p.fontMetrics().horizontalAdvance(left_) - 14);
    p.setFont(font());
    p.setPen(theme::kText);
    p.drawText(line, kFlags | Qt::AlignLeft,
               fontMetrics().elidedText(name_, Qt::ElideRight, line.width()));
    if (!known) return;

    p.setPen(Qt::NoPen);
    p.setBrush(theme::kTrackOff);
    p.drawRoundedRect(track, 1.5, 1.5);
    QRectF seen = track;
    seen.setWidth(track.width() * std::clamp(entry.position / entry.duration, 0.0, 1.0));
    p.setBrush(theme::kAccent);
    p.drawRoundedRect(seen, 1.5, 1.5);
  }

 private:
  QString name_;
  QString left_;  // "" if unknown
};

ContinueList::ContinueList(QWidget* parent) : GlassPanel(parent) {
  setRadius(18);
  setAccessibleName(tr("Continue watching"));
  hide();
}

void ContinueList::setVideos(const std::vector<Entry>& videos) {
  count_ = static_cast<int>(std::min(videos.size(), static_cast<std::size_t>(kMaxRows)));
  while (static_cast<int>(rows_.size()) < count_) {
    auto* row = new Row(this);
    rows_.push_back(row);
    // The video that was pressed: until the mouse is released, a slow drive may answer and move
    // the rows on.
    const auto press = [this, row] { pressed_ = row->entry; };
    connect(row, &Row::pressed, this, press);
    connect(row->forget, &QToolButton::pressed, this, press);
    // Copies: handling these changes the list.
    connect(row, &Row::clicked, this,
            [this] { emit openRequested(QString::fromStdString(pressed_.path)); });
    connect(row->forget, &QToolButton::clicked, this,
            [this] { emit forgetRequested(std::string(pressed_.key)); });
  }
  for (std::size_t i = 0; i < static_cast<std::size_t>(count_); ++i) rows_[i]->setVideo(videos[i]);
  placeRows();
}

QSize ContinueList::preferredSize(const QSize& space) const {
  if (count_ == 0 || space.width() < kMinWidth) return {};
  const int rows = std::min(count_, (space.height() - 2 * kEdge - kHeading) / kRow);
  if (rows < 1) return {};
  return {std::min(space.width(), kMaxWidth), 2 * kEdge + kHeading + rows * kRow};
}

void ContinueList::placeRows() {
  int y = kEdge + kHeading;
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    const bool shown = static_cast<int>(i) < count_ && y + kRow <= height() - kEdge;
    if (shown) rows_[i]->setGeometry(kEdge, y, width() - 2 * kEdge, kRow);
    rows_[i]->setVisible(shown);
    y += kRow;
  }
}

void ContinueList::resizeEvent(QResizeEvent* event) {
  GlassPanel::resizeEvent(event);
  placeRows();
}

void ContinueList::changeEvent(QEvent* event) {
  if (event->type() == QEvent::LanguageChange) {
    setAccessibleName(tr("Continue watching"));
    for (Row* row : rows_) row->setVideo(Entry(row->entry));
    update();
  }
  GlassPanel::changeEvent(event);
}

void ContinueList::paintEvent(QPaintEvent* event) {
  GlassPanel::paintEvent(event);
  QPainter p(this);
  p.setFont(theme::font(13, QFont::Medium));
  p.setPen(theme::kDimText);
  p.drawText(QRect(kEdge + kTextLeft, kEdge + 2, width() - 2 * (kEdge + kTextLeft), kHeading - 4),
             Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, tr("Continue watching"));
}

}  // namespace chobi
