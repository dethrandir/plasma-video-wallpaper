#!/usr/bin/env bash
set -euo pipefail

PKG_ID="org.dethrandir.plasma.videowallpaper"
kpackagetool6 --type Plasma/Wallpaper --remove "$PKG_ID" || rm -rf "$HOME/.local/share/plasma/wallpapers/$PKG_ID"
echo "Removed $PKG_ID"
