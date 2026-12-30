// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/GlassDialog.h"

namespace chobi {

// All shortcuts at a glance.
class ShortcutsDialog final : public GlassDialog {
  Q_OBJECT

 public:
  explicit ShortcutsDialog(QWidget* parent = nullptr);

 protected:
  void keyPressEvent(QKeyEvent* event) override;  // ? closes it too
};

}  // namespace chobi
