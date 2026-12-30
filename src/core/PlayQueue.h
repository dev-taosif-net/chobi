// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chobi::core {

enum class Repeat { Off, One, All };

// Order for files from several folders: folder by folder, each as people expect it (naturalLess).
bool naturalPathLess(std::string_view a, std::string_view b);

// The videos the user lined up. Empty unless there is more than what is playing to see: then the
// video's folder decides what is next. What is shown is what will be played: shuffling changes the
// order itself.
class PlayQueue {
 public:
  static constexpr std::size_t kCapacity = 5000;  // what goes beyond is left out

  const std::vector<std::string>& items() const { return items_; }
  std::size_t size() const { return items_.size(); }
  bool empty() const { return items_.empty(); }
  // Which one is playing. Nothing after that one was removed.
  std::optional<std::size_t> current() const { return current_; }

  void set(std::vector<std::string> items, std::optional<std::size_t> current);
  void append(const std::vector<std::string>& items);
  void clear();
  void setCurrent(std::size_t index);
  void remove(std::size_t index);
  // The one that plays stays the current one, wherever it goes.
  void move(std::size_t from, std::size_t to);
  void sort();
  // What plays goes first, the others follow in any order. `random(n)` returns 0..n-1.
  void shuffle(const std::function<std::size_t(std::size_t)>& random);

  // `steps` from the current one, forwards or backwards; nothing past the ends. With `wrap` the
  // first follows the last.
  std::optional<std::size_t> neighbour(int steps, bool wrap) const;

 private:
  std::vector<std::string> items_;
  std::optional<std::size_t> current_;
  // Where the one that was removed while it played had been: the next one is there now.
  std::size_t gap_ = 0;
};

}  // namespace chobi::core
