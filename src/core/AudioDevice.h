// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace chobi::core {

// Where sound can come out: speakers, headphones, a screen.
struct AudioDevice {
  std::string id;    // the engine's, such as "wasapi/{...}"; "": the one the system uses
  std::string name;  // for people

  bool operator==(const AudioDevice& o) const { return id == o.id && name == o.name; }
};

// What to offer of all the engine lists. That has every device once for each sound system it could
// use: only those of `system`, the one in use ("": unknown, then the first in the list), are real
// choices. `chosen` stays in the list, or nothing would show what is set.
std::vector<AudioDevice> devicesToOffer(const std::vector<AudioDevice>& all,
                                        std::string_view system, std::string_view chosen);

}  // namespace chobi::core
