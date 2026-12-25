// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <QObject>
#include <QTimer>

#include "core/ResumeStore.h"

namespace chobi {

class ResumeService;

// The videos to continue with: saved positions whose video is there right now, newest first.
// Everything that touches a disk runs on worker threads, and nothing ever waits for them.
class UnfinishedVideos final : public QObject {
  Q_OBJECT

 public:
  using Entry = core::ResumeStore::Entry;
  static constexpr std::size_t kMax = 12;  // more than are shown: spares for removed ones
  static constexpr int kPatienceMs = 200;  // for slow drives, before showing what was found

  using FolderCheck = std::function<bool(const QString& path)>;  // is it there?

  // The check is for tests. It is called on worker threads and may take as long as it likes.
  explicit UnfinishedVideos(QObject* parent = nullptr, FolderCheck folderCheck = {});
  ~UnfinishedVideos() override;

  // Looks for them; changed() follows. The old list stays until then.
  void load(const std::shared_ptr<ResumeService>& resume);
  void clear();  // empties the list and stops looking
  void remove(const std::string& key);

  const std::vector<Entry>& videos() const { return videos_; }

 signals:
  void changed();

 private:
  struct Ranked {
    std::size_t rank;  // 0 is the newest
    Entry entry;
  };
  using Folder = std::vector<Ranked>;
  struct Search;

  static std::vector<Folder> byFolder(std::vector<Entry> entries);
  static Folder findIn(const Folder& folder, const Search& search);
  void check(std::vector<Folder> folders);
  void onChecked(Folder found);
  void publish();
  void cancel();

  const FolderCheck folderCheck_;
  std::shared_ptr<Search> search_;  // null: not looking
  std::size_t foldersLeft_ = 0;
  std::map<std::size_t, Entry> found_;  // by rank
  bool published_ = false;              // something of this search is on show
  QTimer patience_;
  std::vector<Entry> videos_;
};

}  // namespace chobi
