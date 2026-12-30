// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "app/GlassDialog.h"
#include "core/PlayQueue.h"

class QLabel;
class QListWidget;

namespace chobi {

// The videos lined up to play. It only shows them and says what the user wants; the window does it
// and answers with setQueue().
class QueueDialog final : public GlassDialog {
  Q_OBJECT

 public:
  explicit QueueDialog(QWidget* parent = nullptr);

  void setQueue(const core::PlayQueue& queue, core::Repeat repeat);
  void dropCurrentRow(const QPoint& at);  // where a dragged row was let go, in the list

 signals:
  void playRequested(std::size_t index);
  void moveRequested(std::size_t from, std::size_t to);
  void removeRequested(std::size_t index);
  void sortRequested();
  void shuffleRequested();
  void clearRequested();
  void repeatRequested(core::Repeat repeat);
  void addRequested(const QStringList& locations);

 private:
  class List;

  void addVideos();
  void addFolder();
  void chooseRepeat();
  void updateButtons();

  List* list_;
  QLabel* empty_;
  QLabel* count_;
  QPushButton* sort_;
  QPushButton* shuffle_;
  QPushButton* remove_;
  QPushButton* clear_;
  QPushButton* repeatButton_;
  core::Repeat repeat_ = core::Repeat::Off;
  QString lastFolder_;
};

}  // namespace chobi
