# Plasma Video Wallpaper

C++ (Qt 6 SceneGraph + FFmpeg) ve QML ile yazılmış hafif, yerel **KDE Plasma 6** video duvar kâğıdı eklentisi.

[English README](README.md)

## Özellikler

- **Tam KDE Plasma 6 entegrasyonu:** Doğrudan Plasma'nın kendi `Plasma/Wallpaper` eklenti sisteminde çalışır. Harici daemon, KWin opaklık hilesi veya kopuk servis yönetimi yoktur. Masaüstü Ayarları'ndan düz resim/renge geçtiğinizde çözücü anında kapanır; "Kaldır" düğmesiyle videoyu tek tıkla temizleyebilirsiniz.
- **Paylaşımlı çözücü havuzu:** Aynı videoyu oynatan birden fazla monitör tek bir FFmpeg çözücüsünü ve tek bir dosya tanıtıcısını paylaşır.
- **Donanım hızlandırma + otomatik yedekleme:** `libavcodec` üzerinden CUDA/NVDEC, VA-API ve Vulkan Video dener; yoksa otomatik olarak çok çekirdekli CPU çözümüne geçer.
- **Monitör bazlı akıllı duraklatma:** `org.kde.taskmanager` ile her monitörü, sanal masaüstünü ve etkinliği ayrı izler. Boş monitörde video her zaman oynamaya devam eder; yalnızca ekran kaplandığında duraklatılır (ayarlanabilir: Ekranı kaplayan/tam ekran pencere, yalnızca tam ekran veya asla). Duraklatıldığında son kare ekranda kalır (siyah ekrana düşmez) ve tüm monitörler duraklatıldığında çözücü tamamen uyur.
- **`QtMultimedia` ve `libmpv` yok:** Ham FFmpeg çıktısı doğrudan Qt SceneGraph opak dokularına (`QSGSimpleTextureNode`) çizilir.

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
