// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/QueueDialog.h"

#include <algorithm>

#include <QActionGroup>
#include <QDir>
#include <QDrag>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include "app/GlassMenu.h"
#include "app/Icons.h"
#include "app/Theme.h"
#include "core/MediaFormats.h"

namespace chobi {
namespace {

constexpr int kWidth = 560;
constexpr int kListHeight = 336;
constexpr int kRowHeight = 42;
enum Role { FolderRole = Qt::UserRole, PlayingRole };

class Row final : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;

  QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override {
    return {0, kRowHeight};
  }

  void paint(QPainter* p, const QStyleOptionViewItem& option,
             const QModelIndex& index) const override {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const QRect r = option.rect.adjusted(4, 1, -4, -1);
    const bool selected = option.state & QStyle::State_Selected;
    if (selected || (option.state & QStyle::State_MouseOver)) {
      p->setPen(Qt::NoPen);
      p->setBrush(selected ? theme::kHover : theme::kInset);
      p->drawRoundedRect(r, 10, 10);
    }
    const bool playing = index.data(PlayingRole).toBool();
    const QRect number(r.x() + 6, r.y(), 40, r.height());
    if (playing) {
      QRect icon(0, 0, 16, 16);
      icon.moveCenter(number.center());
      glyphIcon(Glyph::Play, theme::kAccentText).paint(p, icon);
    } else {
      p->setFont(theme::font(12));
      p->setPen(theme::kDimText);
      p->drawText(number, Qt::AlignCenter, QString::number(index.row() + 1));
    }
    // The name comes first; its folder gets what is left.
    QRect text = r.adjusted(54, 0, -12, 0);
    const QFont nameFont = theme::font(14, playing ? QFont::Medium : QFont::Normal);
    const QString name =
        QFontMetrics(nameFont).elidedText(index.data().toString(), Qt::ElideMiddle, text.width());
    p->setFont(nameFont);
    p->setPen(playing ? theme::kAccentText : theme::kText);
    p->drawText(text, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, name);
    text.setLeft(text.left() + QFontMetrics(nameFont).horizontalAdvance(name) + 16);
    if (text.width() > 40) {
      p->setFont(theme::font(12));
      p->setPen(theme::kDimText);
      p->drawText(text, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine,
                  p->fontMetrics().elidedText(index.data(FolderRole).toString(), Qt::ElideMiddle,
                                              text.width()));
    }
    p->restore();
  }
};

}  // namespace

// Reports where a row is dropped instead of moving it: the order is the window's.
class QueueDialog::List final : public QListWidget {
 public:
  explicit List(QueueDialog* dialog) : QListWidget(dialog), dialog_(dialog) {
    setObjectName(QStringLiteral("queue"));
    setAccessibleName(QueueDialog::tr("Queue"));
    setItemDelegate(new Row(this));
    setFrameShape(QFrame::NoFrame);
    setMouseTracking(true);  // for the highlight under the mouse
    setUniformItemSizes(true);
    setDragDropMode(QAbstractItemView::InternalMove);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    viewport()->setAutoFillBackground(false);
    setFixedSize(kWidth - 2 * kMargin + 8, kListHeight);
  }

 protected:
  // As QListView does it, which would remove the row afterwards: the desktop reports a move.
  void startDrag(Qt::DropActions) override {
    QListWidgetItem* row = currentItem();
    if (!row) return;
    const QRect place = visualItemRect(row);
    auto* drag = new QDrag(this);
    drag->setMimeData(mimeData({row}));
    drag->setPixmap(viewport()->grab(place));
    drag->setHotSpot(viewport()->mapFromGlobal(QCursor::pos()) - place.topLeft());
    drag->exec(Qt::MoveAction);
  }

  void dropEvent(QDropEvent* event) override {
    if (event->source() != this) return;
    event->acceptProposedAction();
    dialog_->dropCurrentRow(event->position().toPoint());
    // As QAbstractItemView leaves it, which isn't called: it would move the row itself.
    stopAutoScroll();
    setState(NoState);
    viewport()->update();
  }

  void keyPressEvent(QKeyEvent* event) override {
    const bool move = event->modifiers().testFlag(Qt::ControlModifier);
    switch (event->key()) {
      case Qt::Key_Up:
        if (move) return moveCurrent(currentRow() - 1);
        break;
      case Qt::Key_Down:
        if (move) return moveCurrent(currentRow() + 1);
        break;
      case Qt::Key_Delete:
        if (currentRow() >= 0) emit dialog_->removeRequested(selected());
        return;
      case Qt::Key_Return:
      case Qt::Key_Enter:
        if (currentRow() >= 0) emit dialog_->playRequested(selected());
        return;
      default:
        break;
    }
    QListWidget::keyPressEvent(event);
  }

 public:
  void drop(const QPoint& at) {
    if (currentRow() < 0) return;
    const QModelIndex over = indexAt(at);
    int before = count();
    if (over.isValid()) before = over.row() + (at.y() > visualRect(over).center().y() ? 1 : 0);
    moveCurrent(before > currentRow() ? before - 1 : before);
  }

 private:
  std::size_t selected() const { return static_cast<std::size_t>(currentRow()); }

  void moveCurrent(int to) {
    if (currentRow() < 0 || to < 0 || to >= count() || to == currentRow()) return;
    const std::size_t from = selected();
    setCurrentRow(to);  // stays with the video
    emit dialog_->moveRequested(from, static_cast<std::size_t>(to));
  }

  QueueDialog* dialog_;
};

QueueDialog::QueueDialog(QWidget* parent) : GlassDialog(tr("Queue"), parent) {
  setObjectName(QStringLiteral("QueueDialog"));
  setFixedWidth(kWidth);

  list_ = new List(this);
  connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
    emit playRequested(static_cast<std::size_t>(list_->row(item)));
  });
  connect(list_, &QListWidget::currentRowChanged, this, &QueueDialog::updateButtons);
  empty_ = makeNote(14, tr("Drop several videos or a folder on the window, or add them here."));
  empty_->setAlignment(Qt::AlignCenter);
  empty_->setWordWrap(true);
  empty_->setFixedSize(list_->size());

  auto* addVideos = makeButton("addVideos", tr("Add videos…"));
  connect(addVideos, &QPushButton::clicked, this, &QueueDialog::addVideos);
  auto* addFolder = makeButton("addFolder", tr("Add folder…"));
  connect(addFolder, &QPushButton::clicked, this, &QueueDialog::addFolder);
  repeatButton_ = makeButton("repeat", {});
  connect(repeatButton_, &QPushButton::clicked, this, &QueueDialog::chooseRepeat);
  shuffle_ = makeButton("shuffle", tr("Shuffle"));
  connect(shuffle_, &QPushButton::clicked, this, &QueueDialog::shuffleRequested);
  sort_ = makeButton("sort", tr("Sort by name"));
  connect(sort_, &QPushButton::clicked, this, &QueueDialog::sortRequested);
  remove_ = makeButton("remove", tr("Remove"));
  connect(remove_, &QPushButton::clicked, this, [this] {
    if (list_->currentRow() >= 0) {
      emit removeRequested(static_cast<std::size_t>(list_->currentRow()));
    }
  });
  clear_ = makeButton("clear", tr("Clear"));
  connect(clear_, &QPushButton::clicked, this, &QueueDialog::clearRequested);
  count_ = makeNote(12, {});

  auto* order = new QHBoxLayout;
  order->setSpacing(8);
  for (QPushButton* b : {shuffle_, sort_, remove_, clear_}) order->addWidget(b);
  order->addStretch();
  auto* add = new QHBoxLayout;
  add->setSpacing(8);
  add->addWidget(addVideos);
  add->addWidget(addFolder);
  add->addStretch();
  add->addWidget(repeatButton_);

  // The rows' text lines up with the title, their highlight reaches a little further.
  auto* rows = new QHBoxLayout;
  rows->setContentsMargins(-4, 0, -4, 0);
  rows->addWidget(list_);
  rows->addWidget(empty_);
  contents()->addWidget(count_);
  contents()->addSpacing(8);
  contents()->addLayout(rows);
  contents()->addSpacing(12);
  contents()->addLayout(order);
  contents()->addSpacing(10);
  contents()->addLayout(add);
  setQueue({}, core::Repeat::Off);
  list_->setFocus();
}

void QueueDialog::setQueue(const core::PlayQueue& queue, core::Repeat repeat) {
  const int selected = list_->currentRow();
  const int scrolled = list_->verticalScrollBar()->value();
  const bool first = list_->count() == 0;
  {
    const QSignalBlocker quiet(list_);
    list_->clear();
    for (std::size_t i = 0; i < queue.size(); ++i) {
      const QString path = QString::fromStdString(queue.items()[i]);
      const bool address = path.contains(QLatin1String("://"));
      const QFileInfo file(path);  // only takes the text apart
      auto* item = new QListWidgetItem(address ? path : file.completeBaseName(), list_);
      if (!address) item->setData(FolderRole, file.dir().dirName());
      item->setData(PlayingRole, queue.current() == i);
      item->setToolTip(QDir::toNativeSeparators(path));
    }
    const int current = queue.current() ? static_cast<int>(*queue.current()) : 0;
    list_->setCurrentRow(std::min(first ? current : selected, list_->count() - 1));
  }
  if (first && list_->currentItem()) {
    list_->scrollToItem(list_->currentItem(), QAbstractItemView::PositionAtCenter);
  } else {
    list_->verticalScrollBar()->setValue(scrolled);
  }
  list_->setVisible(!queue.empty());
  empty_->setVisible(queue.empty());
  count_->setText(queue.empty()       ? QString()
                  : queue.size() == 1 ? tr("1 video")
                                      : tr("%1 videos").arg(queue.size()));
  repeat_ = repeat;
  repeatButton_->setText(repeat == core::Repeat::One   ? tr("Repeat: this video")
                         : repeat == core::Repeat::All ? tr("Repeat: all")
                                                       : tr("Repeat: off"));
  updateButtons();
}

void QueueDialog::dropCurrentRow(const QPoint& at) { list_->drop(at); }

void QueueDialog::updateButtons() {
  sort_->setEnabled(list_->count() > 1);
  shuffle_->setEnabled(list_->count() > 1);
  clear_->setEnabled(list_->count() > 0);
  remove_->setEnabled(list_->currentRow() >= 0);
}

void QueueDialog::addVideos() {
  QStringList patterns;
  for (std::string_view e : core::videoExtensions()) {
    patterns << QStringLiteral("*.") + QString::fromLatin1(e.data(), static_cast<int>(e.size()));
  }
  const QStringList files = QFileDialog::getOpenFileNames(
      this, tr("Add videos"), lastFolder_, tr("Videos (%1)").arg(patterns.join(QLatin1Char(' '))));
  if (files.isEmpty()) return;
  lastFolder_ = QFileInfo(files.first()).absolutePath();
  emit addRequested(files);
}

void QueueDialog::addFolder() {
  const QString folder = QFileDialog::getExistingDirectory(this, tr("Add a folder"), lastFolder_);
  if (folder.isEmpty()) return;
  lastFolder_ = folder;
  emit addRequested({folder});
}

void QueueDialog::chooseRepeat() {
  GlassMenu menu(this);
  auto* group = new QActionGroup(&menu);
  for (const auto& [text, repeat] :
       {std::pair{tr("Off"), core::Repeat::Off}, std::pair{tr("This video"), core::Repeat::One},
        std::pair{tr("All"), core::Repeat::All}}) {
    QAction* action = menu.addAction(text);
    action->setCheckable(true);
    action->setChecked(repeat == repeat_);
    group->addAction(action);
    connect(action, &QAction::triggered, this,
            [this, repeat = repeat] { emit repeatRequested(repeat); });
  }
  menu.exec(repeatButton_->mapToGlobal(QPoint(0, repeatButton_->height() + 4)));
}

}  // namespace chobi
