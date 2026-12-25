// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/AudioChoice.h"

#include "core/Language.h"

namespace chobi::core {

bool isCommentary(const Track& track) {
  const std::string title = toLowerAscii(track.title);
  // commentary, commentaire / comentario, comentário / Kommentar
  for (const char* word : {"comment", "coment", "komment"}) {
    if (title.find(word) != std::string::npos) return true;
  }
  return false;
}

std::string languageToRemember(const Track& picked) {
  return isCommentary(picked) ? std::string() : languageKey(picked.language);
}

bool pickMayCarryOver(const std::vector<Track>& tracks, std::int64_t pickedId,
                      std::string_view language) {
  bool languageAvailable = false;
  const Track* picked = nullptr;
  for (const Track& t : tracks) {
    if (t.type != TrackType::Audio) continue;
    if (t.id == pickedId) picked = &t;
    if (!isCommentary(t) && sameLanguage(t.language, language)) languageAvailable = true;
  }
  if (!picked || isCommentary(*picked)) return false;
  return !languageAvailable || sameLanguage(picked->language, language);
}

std::int64_t replacementForCommentary(const std::vector<Track>& tracks,
                                      std::string_view language) {
  bool needed = false;
  const Track* best = nullptr;
  // Like the engine: language first, then the default flag, then the lowest number.
  const auto rank = [language](const Track& t) {
    return (sameLanguage(t.language, language) ? 2 : 0) + (t.isDefault ? 1 : 0);
  };
  for (const Track& t : tracks) {
    if (t.type != TrackType::Audio) continue;
    if (isCommentary(t)) {
      needed = needed || (t.selected && sameLanguage(t.language, language));
    } else if (!best || rank(t) > rank(*best)) {
      best = &t;
    }
  }
  return needed && best ? best->id : 0;
}

}  // namespace chobi::core
