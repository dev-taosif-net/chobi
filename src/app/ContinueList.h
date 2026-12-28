// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <vector>

#include "app/GlassPanel.h"
#include "core/ResumeStore.h"

namespace chobi {

// "Continue watching" on the start screen: a row per unfinished video, which opens it, with an x
// that forgets it. Like the bars, it never takes keyboard focus, so the shortcuts keep working.
class ContinueList final : public GlassPanel {
  Q_OBJECT

 public:
  using Entry = core::ResumeStore::Entry;
  static constexpr int kMaxRows = 5;

  explicit ContinueList(QWidget* parent = nullptr);

  void setVideos(const std::vector<Entry>& videos);  // newest first
  // With as many rows as fit into `space`; empty if there is nothing to show or no room.
  QSize preferredSize(const QSize& space) const;

 signals:
  void openRequested(const QString& path);
  void forgetRequested(const std::string& key);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;
  void changeEvent(QEvent* event) override;

 private:
  class Row;
  void placeRows();

  std::vector<Row*> rows_;  // the first count_ are in use
  int count_ = 0;
  Entry pressed_;
};

}  // namespace chobi
