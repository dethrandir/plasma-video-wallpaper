# Plasma Video Wallpaper

A lightweight, native **KDE Plasma 6** wallpaper plugin written in C++ (Qt 6 SceneGraph + FFmpeg) and QML.

[Türkçe README](README.tr.md)

## Why this exists

- **First-class KDE Plasma 6 integration:** Lives inside Plasma's own `Plasma/Wallpaper` system — no external daemon, no KWin opacity hacks, no broken enable/disable switches. Switch back to a static image or color in Desktop Settings and the decoder shuts down immediately.
- **Shared decoder pool:** Multiple monitors playing the same video share a single FFmpeg decoder instance and file descriptor.
- **Hardware-accelerated with automatic fallback:** Tries CUDA/NVDEC, VA-API, and Vulkan Video via `libavcodec` and falls back cleanly to multithreaded CPU decoding.
- **Smart per-monitor pause:** Uses `org.kde.taskmanager` per screen, virtual desktop, and activity. Empty monitors keep playing; a monitor pauses only when covered by a maximized or fullscreen window (configurable: Maximized/Fullscreen, Fullscreen only, or Never). Keeps the last frame on screen while paused (never flashes black) and sleeps the decode thread when all monitors are paused.
- **No `QtMultimedia` or `libmpv`:** Direct FFmpeg NV12 decode uploaded in-place to OpenGL `GL_R8`/`GL_RG8` textures and converted on the GPU via a Qt 6 RHI fragment shader (`yuv.frag`).

## Benchmark (2 × 1080p60, fresh `plasmashell`, RTX 5070 Ti)

| Metric | Baseline (`org.kde.color`) | **Plasma Video Wallpaper** | Smart Video Wallpaper Reborn |
|---|---:|---:|---:|
| **CPU (total %)** | 3.9% | **29.9%** | 45.0% |
| **RAM (RSS)** | 671 MiB | **930 MiB** (+259 MiB) | 1269 MiB (+598 MiB) |
| **GPU VRAM** | 86 MiB | **382 MiB** (+296 MiB) | 826 MiB (+740 MiB) |
| **GPU SM** | 0.0% | **0.2%** | 3.8% |
| **NVDEC** | 0.0% | **2.0%** | 5.0% |
| **Threads** | 57 | **64** | 107 |
| **Open video FDs** | 0 | **1 (fully synced)** | 2 |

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
