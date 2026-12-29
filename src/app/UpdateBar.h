// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/GlassPanel.h"

class QLabel;
class QPushButton;

namespace chobi {

// Bar at the top of the window for update notices, and for the offer to add Chobi to the app menu. Its buttons never take keyboard
// focus, so the player's shortcuts keep working while it is shown.
class UpdateBar final : public GlassPanel {
  Q_OBJECT

 public:
  explicit UpdateBar(QWidget* parent = nullptr);

  void showAvailable(const QString& version, bool installInApp);
  void showProgress(qint64 received, qint64 total);
  void showInstalled(const QString& version);
  void showError(const QString& message);
  void offerAppEntry();
  bool isOffering() const { return mode_ == Mode::AppEntry && !isHidden(); }

  QString text() const;
  int preferredHeight(int width) const;  // two rows when the message needs the full width

 signals:
  void layoutChanged();  // preferredHeight() may have changed
  void installClicked();
  void notesClicked();
  void restartClicked();
  void cancelClicked();
  void appEntryAnswered(bool wanted);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;
  void changeEvent(QEvent* event) override;

 private:
  enum class Mode { Available, Downloading, Installed, Error, AppEntry };
  void setMode(Mode mode);
  void updateTexts();
  void placeChildren();
  int buttonsWidth() const;
  bool oneRow(int width) const;
  int textHeight(int width) const;

  Mode mode_ = Mode::Available;
  int percent_ = 0;
  QString detail_;  // the version, or what went wrong
  bool installInApp_ = false;
  QRect progress_;  // the line drawn while downloading
  QLabel* label_;
  QPushButton* primary_;    // Update now / Restart now / Try again / Add
  QPushButton* notes_;      // What's new
  QPushButton* secondary_;  // Later / Cancel / No, thanks
};

}  // namespace chobi
