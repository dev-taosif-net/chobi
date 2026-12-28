// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDialog>

#include "app/Settings.h"

class QCheckBox;
class QPushButton;

namespace chobi {

// A frameless glass panel; drag it by any empty spot.
class SettingsDialog final : public QDialog {
  Q_OBJECT

 public:
  static constexpr int kRadius = 20;

  // `updatesAvailable`: whether this build can update itself (shows the Updates section).
  explicit SettingsDialog(const AppSettings& current, bool updatesAvailable = false,
                          QWidget* parent = nullptr);

  // `base` with the user's choices applied (fields the dialog doesn't edit are kept).
  AppSettings settings(AppSettings base) const;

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
  QCheckBox* showUnfinished_;
  QCheckBox* autoPlayNext_;
  QCheckBox* rememberVolume_;
  QCheckBox* seekPreview_;
  QCheckBox* checkForUpdates_;
  QPushButton* languageButton_;
  QString language_;  // AppSettings::uiLanguage
};

}  // namespace chobi
