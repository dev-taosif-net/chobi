// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ResumeStore.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace chobi::core {
namespace {

constexpr std::string_view kHeaderV1 = "chobi-resume 1";
constexpr std::string_view kHeaderV2 = "chobi-resume 2";
constexpr std::string_view kHeaderV3 = "chobi-resume 3";
constexpr std::string_view kHeaderV4 = "chobi-resume 4";
constexpr std::string_view kHeaderV5 = "chobi-resume 5";

// Keys and paths come from file names, which may contain almost any character. Escape the
// three that would break the line format.
std::string escapeField(std::string_view field) {
  std::string out;
  out.reserve(field.size());
  for (char c : field) {
    switch (c) {
      case '\\': out += "\\\\"; break;
      case '\t': out += "\\t"; break;
      case '\n': out += "\\n"; break;
      default: out += c;
    }
  }
  return out;
}

std::string unescapeField(std::string_view field) {
  std::string out;
  out.reserve(field.size());
  for (std::size_t i = 0; i < field.size(); ++i) {
    if (field[i] == '\\' && i + 1 < field.size()) {
      const char n = field[++i];
      out += n == 't' ? '\t' : n == 'n' ? '\n' : n;
    } else {
      out += field[i];
    }
  }
  return out;
}

// Splits on unescaped tabs (escaped ones are written as "\t", never as a raw tab).
std::vector<std::string_view> splitTabs(std::string_view line) {
  std::vector<std::string_view> out;
  while (true) {
    const std::size_t tab = line.find('\t');
    out.push_back(line.substr(0, tab));
    if (tab == std::string_view::npos) return out;
    line.remove_prefix(tab + 1);
  }
}

template <typename T>
bool parseNumber(std::string_view s, T* out) {
  if (s.empty()) return false;
  const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), *out);
  return ec == std::errc() && ptr == s.data() + s.size();
}

// "" for a number too long to be a time.
std::string formatSeconds(double value) {
  char buf[64];
  const auto [ptr, ec] =
      std::to_chars(buf, buf + sizeof buf, value, std::chars_format::fixed, 1);
  return ec == std::errc() ? std::string(buf, ptr) : std::string();
}

}  // namespace

ResumeStore::ResumeStore(std::size_t capacity) : capacity_(std::max<std::size_t>(capacity, 1)) {}

std::string ResumeStore::makeKey(std::string_view fileName, std::uint64_t sizeBytes) {
  return std::to_string(sizeBytes) + ":" + std::string(fileName);
}

bool ResumeStore::shouldRemember(double position, double duration) {
  if (!std::isfinite(position) || position < kMinPosition) return false;
  if (duration > 0 && position >= duration * kMaxWatchedRatio) return false;
  return true;
}

bool ResumeStore::expired(const Entry& e, std::int64_t now) {
  return now - e.updatedAt > kRetentionSeconds;
}

void ResumeStore::parse(std::string_view text, std::int64_t now) {
  entries_.clear();
  int version = 0;
  bool first = true;
  while (!text.empty()) {
    const std::size_t nl = text.find('\n');
    std::string_view line = text.substr(0, nl);
    text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);

    if (first) {
      first = false;
      version = line == kHeaderV5   ? 5
                : line == kHeaderV4 ? 4
                : line == kHeaderV3 ? 3
                : line == kHeaderV2 ? 2
                : line == kHeaderV1 ? 1
                                    : 0;
      if (version == 0) return;  // unknown format: start fresh rather than misread
      continue;
    }
    if (line.empty()) continue;

    const std::vector<std::string_view> f = splitTabs(line);
    Entry e;
    if (!parseNumber(f[0], &e.position) || !std::isfinite(e.position)) continue;
    if (version == 1) {  // "<seconds>\t<key>"
      if (f.size() != 2 || f[1].empty()) continue;
      e.key = unescapeField(f[1]);
      e.updatedAt = now;  // unknown age: give it a full retention period
    } else {
      // "<seconds>\t<updatedAt>\t<key>\t<path>", since version 3 also "\t<duration>", since
      // version 4 also "\t<fingerprint>", since version 5 also "\t<choices>".
      const std::size_t fields = static_cast<std::size_t>(version) + 2;
      if (f.size() != fields || f[2].empty() || !parseNumber(f[1], &e.updatedAt)) continue;
      // The position is still good without it.
      if (version >= 3 &&
          (!parseNumber(f[4], &e.duration) || !(e.duration > 0) || !std::isfinite(e.duration))) {
        e.duration = 0;
      }
      e.key = unescapeField(f[2]);
      e.path = unescapeField(f[3]);
      if (version >= 4) e.fingerprint = unescapeField(f[5]);
      if (version >= 5) e.choices = parseVideoChoices(unescapeField(f[6]));
    }
    // Saved while the clock was wrong. Such an entry would otherwise outlive the 7 days.
    e.updatedAt = std::clamp<std::int64_t>(e.updatedAt, 0, now);
    put(std::move(e));
  }
}

std::string ResumeStore::serialize() const {
  std::string out(kHeaderV5);
  out += '\n';
  for (const Entry& e : entries_) {
    const std::string position = formatSeconds(e.position);
    if (position.empty()) continue;
    out += position;
    out += '\t';
    out += std::to_string(e.updatedAt);
    out += '\t';
    out += escapeField(e.key);
    out += '\t';
    out += escapeField(e.path);
    out += '\t';
    out += formatSeconds(e.duration);
    out += '\t';
    out += escapeField(e.fingerprint);
    out += '\t';
    out += escapeField(core::serialize(e.choices));
    out += '\n';
  }
  return out;
}

std::optional<double> ResumeStore::lookup(std::string_view key, std::int64_t now) const {
  for (const Entry& e : entries_) {
    if (e.key != key) continue;
    if (expired(e, now) || e.position <= 0) return std::nullopt;
    return e.position;
  }
  return std::nullopt;
}

void ResumeStore::record(std::string_view key, std::string_view path, double position,
                         double duration, std::int64_t now, std::string_view fingerprint,
                         const VideoChoices& choices) {
  if (key.empty()) return;
  const bool remember = shouldRemember(position, duration);
  if (remember || !choices.empty()) {
    const bool known = std::isfinite(duration) && duration > 0;
    const Entry* before = fingerprint.empty() ? find(key) : nullptr;
    put({std::string(key), std::string(path), remember ? position : 0, now, known ? duration : 0,
         before ? before->fingerprint : std::string(fingerprint), choices});
  } else {
    remove(key);
  }
}

std::vector<ResumeStore::Entry> ResumeStore::unfinished(std::int64_t now) const {
  std::vector<Entry> out;
  for (auto e = entries_.rbegin(); e != entries_.rend(); ++e) {
    if (!e->path.empty() && !expired(*e, now) && shouldRemember(e->position, e->duration)) {
      out.push_back(*e);
    }
  }
  std::stable_sort(out.begin(), out.end(),
                   [](const Entry& a, const Entry& b) { return a.updatedAt > b.updatedAt; });
  return out;
}

const ResumeStore::Entry* ResumeStore::find(std::string_view key) const {
  const auto it = std::find_if(entries_.begin(), entries_.end(),
                               [key](const Entry& e) { return e.key == key; });
  return it == entries_.end() ? nullptr : &*it;
}

std::vector<ResumeStore::Entry> ResumeStore::withSize(std::uint64_t sizeBytes) const {
  const std::string start = std::to_string(sizeBytes) + "-";
  std::vector<Entry> out;
  for (auto e = entries_.rbegin(); e != entries_.rend(); ++e) {
    if (e->fingerprint.compare(0, start.size(), start) == 0) out.push_back(*e);
  }
  return out;
}

void ResumeStore::rename(std::string_view key, std::string_view newKey, std::string_view newPath) {
  const Entry* entry = find(key);
  if (!entry) return;
  Entry changed = *entry;
  changed.key = newKey;
  changed.path = newPath;
  if (key != newKey) remove(newKey);
  std::replace_if(
      entries_.begin(), entries_.end(), [key](const Entry& e) { return e.key == key; }, changed);
}

void ResumeStore::detach(std::string_view key) {
  const Entry* entry = find(key);
  if (!entry) return;
  if (entry->fingerprint.empty()) {
    remove(key);
  } else {
    rename(key, "moved:" + entry->fingerprint, {});
  }
}

void ResumeStore::remove(std::string_view key) {
  entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                [&](const Entry& e) { return e.key == key; }),
                 entries_.end());
}

bool ResumeStore::pruneExpired(std::int64_t now) {
  const std::size_t before = entries_.size();
  entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                [now](const Entry& e) { return expired(e, now); }),
                 entries_.end());
  return entries_.size() != before;
}

void ResumeStore::put(Entry entry) {
  remove(entry.key);
  entries_.push_back(std::move(entry));
  if (entries_.size() > capacity_) {
    entries_.erase(entries_.begin(), entries_.begin() + (entries_.size() - capacity_));
  }
}

}  // namespace chobi::core
