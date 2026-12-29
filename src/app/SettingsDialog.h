// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include <QDialog>

#include "app/Settings.h"

class QCheckBox;
class QLabel;
class QPushButton;

namespace chobi {

// Choices in the settings that only some systems have.
struct SettingsOffers {
  bool updates = false;          // this build can update itself
  bool aboveOnWayland = false;   // see AppSettings::aboveOnWayland
  std::optional<bool> appEntry;  // Chobi can add itself to the app menu, and whether it is there
};

// A frameless glass panel; drag it by any empty spot.
class SettingsDialog final : public QDialog {
  Q_OBJECT

 public:
  static constexpr int kRadius = 20;

  explicit SettingsDialog(const AppSettings& current, const SettingsOffers& offers = {},
                          QWidget* parent = nullptr);

  // `base` with the user's choices applied (fields the dialog doesn't edit are kept).
  AppSettings settings(AppSettings base) const;
  bool wantsAppEntry() const;

  // Leaves the longest explanation to a tooltip if the dialog is higher than this.
  void fitInto(int height);

 signals:
  void forgetPositionsRequested();
  void checkNowRequested();

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;

 private:
  QWidget* makeLanguageRow();
  void chooseLanguage(const QString& language);

  QCheckBox* resume_;
  QLabel* hint_;  // under resume_
  QCheckBox* showUnfinished_;
  QCheckBox* autoPlayNext_;
  QCheckBox* rememberVolume_;
  QCheckBox* seekPreview_;
  QCheckBox* checkForUpdates_;
  QCheckBox* appEntry_;
  QCheckBox* aboveOnWayland_;
  QPushButton* languageButton_;
  QString language_;  // AppSettings::uiLanguage
};

}  // namespace chobi
