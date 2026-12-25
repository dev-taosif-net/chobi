// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace chobi::core {

struct Box {
  int x = 0, y = 0, width = 0, height = 0;
};

// The smallest mini player: its controls and the next-episode notice still fit side by side.
inline constexpr int kMiniMinWidth = 240;
inline constexpr int kMiniMinHeight = 135;

// Where the mini player opens: the bottom right corner of `area`, the part of the screen the
// desktop leaves to windows. It has the video's shape (`aspect` = width / height, 0: unknown), and
// about the same size on the screen for every shape.
Box miniPlayerPlace(const Box& area, double aspect);

// The same window for a video of another shape: as large as the user has made it, and still in the
// corner of the screen it is closest to.
Box miniPlayerReshaped(const Box& window, const Box& area, double aspect);

// `window`, moved into `area` where it sticks out, and no larger than it.
Box movedInto(const Box& window, const Box& area);

}  // namespace chobi::core
