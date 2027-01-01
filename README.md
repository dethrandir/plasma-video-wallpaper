# Plasma Video Wallpaper

A lightweight, native **KDE Plasma 6** wallpaper plugin written in C++ (Qt 6 SceneGraph + FFmpeg) and QML.

[Türkçe README](README.tr.md)

## Why this exists

- **First-class KDE Plasma 6 integration:** Lives inside Plasma's own `Plasma/Wallpaper` system — no external daemon, no KWin opacity hacks, no broken enable/disable switches. Switch back to a static image or color in Desktop Settings and the decoder shuts down immediately.
- **Shared decoder pool:** Multiple monitors playing the same video share a single FFmpeg decoder instance and file descriptor.
- **Hardware-accelerated with automatic fallback:** Tries CUDA/NVDEC, VA-API, and Vulkan Video via `libavcodec` and falls back cleanly to multithreaded CPU decoding.
- **Smart per-monitor pause:** Uses `org.kde.taskmanager` per screen, virtual desktop, and activity. Empty monitors keep playing; a monitor pauses only when covered by a maximized or fullscreen window (configurable: Maximized/Fullscreen, Fullscreen only, or Never). Keeps the last frame on screen while paused (never flashes black) and sleeps the decode thread when all monitors are paused.
- **No `QtMultimedia` or `libmpv`:** Direct FFmpeg decode into Qt SceneGraph opaque textures (`QSGSimpleTextureNode`).

## Requirements

- KDE Plasma 6 (`kpackagetool6`)
- Qt 6 development headers (`Qt6Core`, `Qt6Gui`, `Qt6Qml`, `Qt6Quick`)
- FFmpeg development libraries (`libavformat`, `libavcodec`, `libavutil`, `libswscale`)
- CMake ≥ 3.22, C++20 compiler, `pkg-config`

## Install

No root privileges required:

```bash
./install.sh
```

Then right-click your desktop → **Desktop and Wallpaper** → **Wallpaper type: Video Wallpaper** → pick a video file → **Apply**.

## Uninstall

```bash
./uninstall.sh
```

## License

MIT
