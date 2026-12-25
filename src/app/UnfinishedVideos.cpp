// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/UnfinishedVideos.h"

#include <atomic>
#include <utility>

#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QThreadPool>

#include "app/Background.h"
#include "app/ResumeService.h"

namespace chobi {

// Shared with the workers, one of which may be stuck long after the owner lost interest or is gone.
struct UnfinishedVideos::Search {
  std::atomic<bool> stopped{false};
  QMutex mutex;
  UnfinishedVideos* owner;  // null once stopped
  const FolderCheck isFolder;

  explicit Search(UnfinishedVideos* o) : owner(o), isFolder(o->folderCheck_) {}

  // Runs `result` on the owner's thread, unless this search was given up by then.
  static void deliver(const std::shared_ptr<Search>& self,
                      std::function<void(UnfinishedVideos*)> result) {
    QMutexLocker lock(&self->mutex);
    UnfinishedVideos* owner = self->owner;
    if (!owner) return;
    QMetaObject::invokeMethod(
        owner,
        [owner, self, result = std::move(result)] {
          if (owner->search_ == self) result(owner);
        },
        Qt::QueuedConnection);
  }
};

UnfinishedVideos::UnfinishedVideos(QObject* parent, FolderCheck folderCheck)
    : QObject(parent),
      folderCheck_(folderCheck ? std::move(folderCheck)
                               : [](const QString& path) { return QFileInfo(path).isDir(); }) {
  patience_.setSingleShot(true);
  patience_.setInterval(kPatienceMs);
  connect(&patience_, &QTimer::timeout, this, &UnfinishedVideos::publish);
}

UnfinishedVideos::~UnfinishedVideos() { cancel(); }

void UnfinishedVideos::load(const std::shared_ptr<ResumeService>& resume) {
  cancel();
  search_ = std::make_shared<Search>(this);
  // Among the saves, so that positions saved or forgotten just before count.
  background::saves().start([search = search_, resume] {
    if (search->stopped) return;
    std::vector<Folder> folders = byFolder(resume->unfinished());
    Search::deliver(search, [folders = std::move(folders)](UnfinishedVideos* self) {
      self->check(folders);
    });
  });
}

std::vector<UnfinishedVideos::Folder> UnfinishedVideos::byFolder(std::vector<Entry> entries) {
  std::vector<Folder> folders;
  QHash<QString, std::size_t> index;
  for (std::size_t rank = 0; rank < entries.size(); ++rank) {
    const QString path = QFileInfo(QString::fromStdString(entries[rank].path)).absolutePath();
    const auto known = index.constFind(path);
    const std::size_t i = known == index.constEnd() ? folders.size() : *known;
    if (i == folders.size()) {
      index.insert(path, i);
      folders.emplace_back();
    }
    folders[i].push_back({rank, std::move(entries[rank])});
  }
  return folders;
}

// One task per folder: those on a drive that is offline must not hold up the others.
void UnfinishedVideos::check(std::vector<Folder> folders) {
  foldersLeft_ = folders.size();
  if (folders.empty()) publish();
  for (Folder& folder : folders) {
    background::checks().start([search = search_, folder = std::move(folder)] {
      Folder found = findIn(folder, *search);
      Search::deliver(search, [found = std::move(found)](UnfinishedVideos* self) {
        self->onChecked(found);
      });
    });
  }
}

UnfinishedVideos::Folder UnfinishedVideos::findIn(const Folder& folder, const Search& search) {
  Folder found;
  if (search.stopped) return found;
  // Asking for one file on an offline share takes seconds: don't ask for each of them.
  const QFileInfo first(QString::fromStdString(folder.front().entry.path));
  if (!search.isFolder(first.absolutePath())) return found;
  for (const Ranked& video : folder) {
    if (search.stopped || found.size() == kMax) break;
    if (!ResumeService::isDeletedOrReplaced(video.entry.key,
                                            QString::fromStdString(video.entry.path))) {
      found.push_back(video);
    }
  }
  return found;
}

void UnfinishedVideos::onChecked(Folder found) {
  for (Ranked& video : found) found_.emplace(video.rank, std::move(video.entry));
  if (--foldersLeft_ == 0 || published_) {
    publish();
  } else if (!found.empty() && !patience_.isActive()) {
    patience_.start();  // the rest usually follows at once; then the list appears in one go
  }
}

void UnfinishedVideos::publish() {
  patience_.stop();
  published_ = true;
  videos_.clear();
  for (const auto& [rank, entry] : found_) {
    if (videos_.size() == kMax) break;
    videos_.push_back(entry);
  }
  emit changed();
}

void UnfinishedVideos::remove(const std::string& key) {
  for (auto it = found_.begin(); it != found_.end();) {
    it = it->second.key == key ? found_.erase(it) : std::next(it);
  }
  publish();
}

void UnfinishedVideos::clear() {
  cancel();
  if (videos_.empty()) return;
  videos_.clear();
  emit changed();
}

void UnfinishedVideos::cancel() {
  patience_.stop();
  found_.clear();
  foldersLeft_ = 0;
  published_ = false;
  if (!search_) return;
  search_->stopped = true;
  {
    QMutexLocker lock(&search_->mutex);
    search_->owner = nullptr;
  }
  search_.reset();
}

}  // namespace chobi
