// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/AudioDevice.h"

#include <algorithm>

namespace chobi::core {

std::vector<AudioDevice> devicesToOffer(const std::vector<AudioDevice>& all,
                                        std::string_view system, std::string_view chosen) {
  const auto systemOf = [](const AudioDevice& d) {
    return std::string_view(d.id).substr(0, d.id.find('/'));
  };
  // Without a "/" it is a sound system's own default: the same as the one for "" in most cases.
  const auto isDevice = [](const AudioDevice& d) { return d.id.find('/') != std::string::npos; };
  const bool known = std::any_of(all.begin(), all.end(), [&](const AudioDevice& d) {
    return isDevice(d) && systemOf(d) == system;
  });
  if (!known) {
    const auto first = std::find_if(all.begin(), all.end(), isDevice);
    system = first == all.end() ? std::string_view() : systemOf(*first);
  }
  std::vector<AudioDevice> out;
  for (const AudioDevice& d : all) {
    if (!d.id.empty() && ((isDevice(d) && systemOf(d) == system) || d.id == chosen))
      out.push_back(d);
  }
  const bool listed = chosen.empty() || std::any_of(out.begin(), out.end(),
                                                    [&](const auto& d) { return d.id == chosen; });
  if (!listed) out.push_back({std::string(chosen), std::string(chosen)});
  return out;
}

}  // namespace chobi::core
