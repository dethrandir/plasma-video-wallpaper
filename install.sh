#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$ROOT_DIR/build"
PKG_ID="org.dethrandir.plasma.videowallpaper"
TARGET_DIR="$HOME/.local/share/plasma/wallpapers/$PKG_ID"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" -j"$(nproc)"

# Stage the package with the compiled native QML plugin
STAGE_DIR="$BUILD_DIR/stage"
rm -rf "$STAGE_DIR"
cp -r "$ROOT_DIR/package" "$STAGE_DIR"
mkdir -p "$STAGE_DIR/contents/ui/native"
cp "$BUILD_DIR/libvideowallpapernative.so" "$STAGE_DIR/contents/ui/native/libvideowallpapernative.so"

if [ -d "$TARGET_DIR" ]; then
    kpackagetool6 --type Plasma/Wallpaper --upgrade "$STAGE_DIR"
else
    kpackagetool6 --type Plasma/Wallpaper --install "$STAGE_DIR"
fi

echo "Installed $PKG_ID to $TARGET_DIR"
