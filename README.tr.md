# Plasma Video Wallpaper

C++ (Qt 6 SceneGraph + FFmpeg) ve QML ile yazılmış hafif, yerel **KDE Plasma 6** video duvar kâğıdı eklentisi.

[English README](README.md)

## Özellikler

- **Tam KDE Plasma 6 entegrasyonu:** Doğrudan Plasma'nın kendi `Plasma/Wallpaper` eklenti sisteminde çalışır. Harici daemon, KWin opaklık hilesi veya kopuk servis yönetimi yoktur. Masaüstü Ayarları'ndan düz resim/renge geçtiğinizde çözücü anında kapanır; "Kaldır" düğmesiyle videoyu tek tıkla temizleyebilirsiniz.
- **Paylaşımlı çözücü havuzu:** Aynı videoyu oynatan birden fazla monitör tek bir FFmpeg çözücüsünü ve tek bir dosya tanıtıcısını paylaşır.
- **Donanım hızlandırma + otomatik yedekleme:** `libavcodec` üzerinden CUDA/NVDEC, VA-API ve Vulkan Video dener; yoksa otomatik olarak çok çekirdekli CPU çözümüne geçer.
- **Monitör bazlı akıllı duraklatma:** `org.kde.taskmanager` ile her monitörü, sanal masaüstünü ve etkinliği ayrı izler. Boş monitörde video her zaman oynamaya devam eder; yalnızca ekran kaplandığında duraklatılır (ayarlanabilir: Ekranı kaplayan/tam ekran pencere, yalnızca tam ekran veya asla). Duraklatıldığında son kare ekranda kalır (siyah ekrana düşmez) ve tüm monitörler duraklatıldığında çözücü tamamen uyur.
- **`QtMultimedia` ve `libmpv` yok:** Ham FFmpeg `NV12` çıktısı yerinde OpenGL `GL_R8`/`GL_RG8` dokularına yüklenir ve GPU üzerinde Qt 6 RHI fragment shader (`yuv.frag`) ile RGB'ye çevrilir.

## Kaynak Ölçümü (2 × 1080p60, taze `plasmashell`, RTX 5070 Ti)

| Metrik | Taban (`org.kde.color`) | **Plasma Video Wallpaper** | Smart Video Wallpaper Reborn |
|---|---:|---:|---:|
| **CPU (toplam %)** | %3.9 | **%29.9** | %45.0 |
| **RAM (RSS)** | 671 MiB | **930 MiB** (+259 MiB) | 1269 MiB (+598 MiB) |
| **GPU VRAM** | 86 MiB | **382 MiB** (+296 MiB) | 826 MiB (+740 MiB) |
| **GPU SM** | %0.0 | **%0.2** | %3.8 |
| **NVDEC** | %0.0 | **%2.0** | %5.0 |
| **Thread Sayısı** | 57 | **64** | 107 |
| **Açık Video FD** | 0 | **1 (tam senkron)** | 2 |

## Kurulum

Root yetkisi gerekmez:

```bash
./install.sh
```

Ardından masaüstüne sağ tıklayın → **Masaüstü ve Duvar Kâğıdı** → **Duvar Kâğıdı Türü: Video Duvar Kâğıdı** → videonuzu seçip **Uygula** deyin.

## Kaldırma

```bash
./uninstall.sh
```

## Lisans

MIT
