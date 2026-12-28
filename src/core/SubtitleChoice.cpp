// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/SubtitleChoice.h"

#include "core/Language.h"

namespace chobi::core {

std::int64_t secondSubtitle(const std::vector<Track>& tracks, std::string_view language) {
  const Track* best = nullptr;
  bool selected = false;
  // Forced ones only have the few lines in another language, SDH ones also describe sounds.
  const auto rank = [](const Track& t) { return t.forced ? 0 : t.hearingImpaired ? 1 : 2; };
  for (const Track& t : tracks) {
    if (t.type != TrackType::Subtitle) continue;
    if (t.selected) {
      if (sameLanguage(t.language, language)) return 0;
      selected = true;
    } else if (!isPictureSubtitle(t) && sameLanguage(t.language, language) &&
               (!best || rank(t) > rank(*best))) {
      best = &t;
    }
  }
  return selected && best ? best->id : 0;
}

}  // namespace chobi::core
