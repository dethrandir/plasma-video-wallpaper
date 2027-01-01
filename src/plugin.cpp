#include "plugin.h"
#include "videoitem.h"

#include <QtQml/qqml.h>

void VideoWallpaperNativePlugin::registerTypes(const char *uri) {
    qmlRegisterType<VideoWallpaperItem>(uri, 1, 0, "VideoWallpaperItem");
}
