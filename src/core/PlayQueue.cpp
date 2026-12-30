// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/PlayQueue.h"

#include <algorithm>
#include <numeric>
#include <utility>

#include "core/Episodes.h"

namespace chobi::core {

bool naturalPathLess(std::string_view a, std::string_view b) {
  while (true) {
    const std::size_t slashA = a.find('/'), slashB = b.find('/');
    const std::string_view partA = a.substr(0, slashA), partB = b.substr(0, slashB);
    const bool fileA = slashA == std::string_view::npos, fileB = slashB == std::string_view::npos;
    if (fileA != fileB) return fileA;  // a folder's own videos come before those further down
    if (partA != partB || fileA) return naturalLess(partA, partB);
    a.remove_prefix(slashA + 1);
    b.remove_prefix(slashB + 1);
  }
}

void PlayQueue::set(std::vector<std::string> items, std::optional<std::size_t> current) {
  items_ = std::move(items);
  if (items_.size() > kCapacity) items_.resize(kCapacity);
  current_ = current && *current < items_.size() ? current : std::nullopt;
  gap_ = 0;
}

void PlayQueue::append(const std::vector<std::string>& items) {
  const std::size_t room = kCapacity - std::min(kCapacity, items_.size());
  items_.insert(items_.end(), items.begin(),
                items.begin() + static_cast<std::ptrdiff_t>(std::min(room, items.size())));
}

void PlayQueue::clear() { set({}, std::nullopt); }

void PlayQueue::setCurrent(std::size_t index) {
  if (index < items_.size()) current_ = index;
}

void PlayQueue::remove(std::size_t index) {
  if (index >= items_.size()) return;
  items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(index));
  if (!current_) {
    if (index < gap_) --gap_;
  } else if (index == *current_) {
    gap_ = index;
    current_.reset();
  } else if (index < *current_) {
    --*current_;
  }
}

void PlayQueue::move(std::size_t from, std::size_t to) {
  if (from >= items_.size() || to >= items_.size() || from == to) return;
  const auto at = [this](std::size_t i) { return items_.begin() + static_cast<std::ptrdiff_t>(i); };
  if (from < to) {
    std::rotate(at(from), at(from + 1), at(to + 1));
  } else {
    std::rotate(at(to), at(from), at(from + 1));
  }
  if (!current_) return;
  if (*current_ == from) {
    current_ = to;
  } else if (from < *current_ && to >= *current_) {
    --*current_;
  } else if (from > *current_ && to <= *current_) {
    ++*current_;
  }
}

void PlayQueue::sort() {
  std::vector<std::size_t> order(items_.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::stable_sort(order.begin(), order.end(), [this](std::size_t a, std::size_t b) {
    return naturalPathLess(items_[a], items_[b]);
  });
  std::vector<std::string> sorted;
  sorted.reserve(items_.size());
  std::optional<std::size_t> current;
  for (std::size_t i : order) {
    if (current_ == i) current = sorted.size();
    sorted.push_back(std::move(items_[i]));
  }
  items_ = std::move(sorted);
  current_ = current;
  gap_ = 0;
}

void PlayQueue::shuffle(const std::function<std::size_t(std::size_t)>& random) {
  std::size_t first = 0;
  if (current_) {
    move(*current_, 0);
    first = 1;
  }
  gap_ = 0;
  for (std::size_t i = items_.size(); i > first + 1; --i) {
    const std::size_t pick = first + random(i - first);
    std::swap(items_[i - 1], items_[std::min(pick, i - 1)]);
  }
}

std::optional<std::size_t> PlayQueue::neighbour(int steps, bool wrap) const {
  if (items_.empty() || steps == 0) return std::nullopt;
  const auto size = static_cast<std::ptrdiff_t>(items_.size());
  std::ptrdiff_t target = 0;
  if (current_) {
    target = static_cast<std::ptrdiff_t>(*current_) + steps;
  } else {
    target = static_cast<std::ptrdiff_t>(gap_) + (steps > 0 ? steps - 1 : steps);
  }
  if (wrap) {
    target = (target % size + size) % size;
  } else if (target < 0 || target >= size) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(target);
}

}  // namespace chobi::core
