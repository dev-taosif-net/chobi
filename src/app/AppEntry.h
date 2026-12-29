// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>

namespace chobi {

// Chobi's place among the desktop's apps: in the app menu and under "Open with", with its icon. A
// package or an installer puts it there. An AppImage is only a file, so it has to do that itself,
// and only when the user wants it.
class AppEntry {
 public:
  struct Places {
    QString appImage;     // "": not running as an AppImage, so nothing to do
    QString shipped;      // the share folder inside the AppImage
    QString userData;     // ~/.local/share
    QStringList systemData;  // /usr/share and others
  };
  static Places defaultPlaces();

  explicit AppEntry(Places places = defaultPlaces());

  // Whether Chobi can add itself: false also if a package or another tool already did.
  bool isPossible() const;
  bool exists() const;  // the one made here
  // The rest writes files: not on the UI thread.
  bool add();
  void remove();
  void followAppImage();  // the entry goes on working after the file was moved or renamed

  // The entry for an AppImage at `path`, from the one that comes with it.
  static QByteArray entryFor(const QByteArray& shipped, const QString& path);

 private:
  QString entryPath() const;
  QString iconPath() const;
  void tellDesktop() const;

  Places places_;
};

}  // namespace chobi
