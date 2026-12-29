#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Looks whether everything a desktop needs is in the AppImage. Without some of it Chobi still
# starts, only worse, and nobody would notice before a release.
# Usage: check-appimage.sh APPIMAGE
set -euo pipefail

appimage="$(realpath "${1:?usage: check-appimage.sh APPIMAGE}")"
dir="$(mktemp -d)"
trap 'rm -rf "$dir"' EXIT
cd "$dir"
"$appimage" --appimage-extract >/dev/null
root=squashfs-root
failed=0
need() {  # need WHAT_FOR PATH...
  local what="$1"
  shift
  for path in "$@"; do
    compgen -G "$root/$path" >/dev/null || { echo "missing for $what: $path"; failed=1; }
  done
}

need "Wayland" 'usr/plugins/platforms/libqwayland*.so' 'usr/plugins/wayland-shell-integration/libxdg-shell.so'
need "a title bar on GNOME" usr/plugins/wayland-decoration-client/libadwaita.so
need "X11" usr/plugins/platforms/libqxcb.so 'usr/plugins/xcbglintegrations/libqxcb-egl-integration.so'
need "the system's file dialogs" usr/plugins/platformthemes/libqxdgdesktopportal.so
need "the app menu" usr/share/applications/io.github.dev_taosif_net.Chobi.desktop \
  usr/share/icons/hicolor/scalable/apps/io.github.dev_taosif_net.Chobi.svg

# What the program is started with: the last hook wins.
theme="$(cd "$root" && env -u QT_QPA_PLATFORMTHEME XDG_CURRENT_DESKTOP=ubuntu:GNOME bash -c '
  this_dir="$PWD"
  while read -r hook; do . "./apprun-hooks/$hook"; done \
    < <(sed -n "s/^source .*apprun-hooks.*\/\"\(.*\)\"$/\1/p" AppRun)
  echo "$QT_QPA_PLATFORMTHEME"')"
if [[ "$theme" != xdgdesktopportal ]]; then
  echo "file dialogs: started with the theme \"$theme\", not the desktop's portal"
  failed=1
fi
grep -q '^StartupNotify=true$' "$root/usr/share/applications/io.github.dev_taosif_net.Chobi.desktop" || {
  echo "the menu entry lacks StartupNotify: a video opened while Chobi runs stays in the background"
  failed=1
}
[[ $failed == 0 ]] && echo "$(basename "$appimage"): complete"
exit $failed
