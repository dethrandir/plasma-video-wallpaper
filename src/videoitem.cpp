#include "videoitem.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QMetaObject>
#include <QPointer>
#include <QQuickWindow>
#include <QSGSimpleRectNode>
#include <QSGSimpleTextureNode>

#include <algorithm>
#include <cmath>

VideoWallpaperItem::VideoWallpaperItem(QQuickItem *parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    initSessionMonitors();
}

void VideoWallpaperItem::initSessionMonitors() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }

    bus.connect(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/KWin"),
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("showingDesktopChanged"),
        this,
        SLOT(onShowingDesktopChanged(bool))
    );

    QDBusInterface kwin(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/KWin"),
        QStringLiteral("org.kde.KWin"),
        bus
    );
    if (kwin.isValid()) {
        const QVariant prop = kwin.property("showingDesktop");
        if (prop.isValid()) {
            m_showingDesktop = prop.toBool();
        }
    }

    bus.connect(
        QStringLiteral("org.freedesktop.ScreenSaver"),
        QStringLiteral("/ScreenSaver"),
        QStringLiteral("org.freedesktop.ScreenSaver"),
        QStringLiteral("ActiveChanged"),
        this,
        SLOT(onScreenSaverActiveChanged(bool))
    );
}

void VideoWallpaperItem::onShowingDesktopChanged(bool showing) {
    if (m_showingDesktop == showing) {
        return;
    }
    m_showingDesktop = showing;
    emit showingDesktopChanged();
}

void VideoWallpaperItem::onScreenSaverActiveChanged(bool active) {
    if (m_screenLocked == active) {
        return;
    }
    m_screenLocked = active;
    emit screenLockedChanged();
}

VideoWallpaperItem::~VideoWallpaperItem() {
    detachDecoder();
}

void VideoWallpaperItem::setSource(const QString &source) {
    if (m_source == source) {
        return;
    }
    m_source = source;
    emit sourceChanged();
    attachDecoder();
}

void VideoWallpaperItem::setPaused(bool paused) {
    if (m_paused == paused) {
        return;
    }
    m_paused = paused;
    if (m_decoder && m_subId != 0) {
        m_decoder->setPaused(m_subId, m_paused);
    }
    emit pausedChanged();
}

void VideoWallpaperItem::setPlaybackRate(double rate) {
    const double clamped = std::clamp(rate, 0.1, 4.0);
    if (std::abs(m_playbackRate - clamped) < 0.001) {
        return;
    }
    m_playbackRate = clamped;
    if (m_decoder && m_subId != 0) {
        m_decoder->setPlaybackRate(m_subId, m_playbackRate);
    }
    emit playbackRateChanged();
}

void VideoWallpaperItem::setFillMode(int mode) {
    if (m_fillMode == mode) {
        return;
    }
    m_fillMode = mode;
    emit fillModeChanged();
    update();
}

void VideoWallpaperItem::setBackgroundColor(const QColor &color) {
    if (m_backgroundColor == color) {
        return;
    }
    m_backgroundColor = color;
    emit backgroundColorChanged();
    update();
}

void VideoWallpaperItem::detachDecoder() {
    if (m_decoder && m_subId != 0) {
        const QString oldPath = m_decoder->path();
        m_decoder->unsubscribe(m_subId);
        m_subId = 0;
        m_decoder.reset();
        SharedDecoderPool::instance().pruneUnused(oldPath);
    }
}

void VideoWallpaperItem::attachDecoder() {
    detachDecoder();

    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_pendingFrame.reset();
        m_frameDirty = true;
    }
    if (m_hasFrame) {
        m_hasFrame = false;
        emit hasFrameChanged();
    }
    m_meta = VideoMetadata{};
    emit metadataChanged();

    if (m_source.trimmed().isEmpty()) {
        update();
        return;
    }

    m_decoder = SharedDecoderPool::instance().acquire(m_source);
    if (!m_decoder) {
        update();
        return;
    }

    QPointer<VideoWallpaperItem> self(this);
    m_subId = m_decoder->subscribe(
        m_paused,
        m_playbackRate,
        [self](std::shared_ptr<const QImage> frame) {
            if (self) {
                self->onFrameReceived(std::move(frame));
            }
        },
        [self](const VideoMetadata &meta) {
            if (self) {
                QMetaObject::invokeMethod(
                    self,
                    [self, meta]() {
                        if (self) {
                            self->onMetaReceived(meta);
                        }
                    },
                    Qt::QueuedConnection
                );
            }
        }
    );
}

void VideoWallpaperItem::onFrameReceived(std::shared_ptr<const QImage> frame) {
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_pendingFrame = std::move(frame);
        m_frameDirty = true;
    }
    QMetaObject::invokeMethod(
        this,
        [this]() {
            if (!m_hasFrame) {
                m_hasFrame = true;
                emit hasFrameChanged();
            }
            update();
        },
        Qt::QueuedConnection
    );
}

void VideoWallpaperItem::onMetaReceived(const VideoMetadata &meta) {
    m_meta = meta;
    emit metadataChanged();
}

QSGNode *VideoWallpaperItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    const QRectF bounds = boundingRect();
    if (bounds.isEmpty() || !window()) {
        delete oldNode;
        return nullptr;
    }

    auto *rootNode = static_cast<QSGSimpleRectNode *>(oldNode);
    if (!rootNode) {
        rootNode = new QSGSimpleRectNode(bounds, m_backgroundColor);
    } else {
        rootNode->setRect(bounds);
        rootNode->setColor(m_backgroundColor);
    }

    std::shared_ptr<const QImage> frame;
    bool dirty = false;
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        frame = m_pendingFrame;
        dirty = m_frameDirty;
        m_frameDirty = false;
    }

    auto *texNode = static_cast<QSGSimpleTextureNode *>(rootNode->firstChild());

    if (!frame || frame->isNull()) {
        if (texNode) {
            rootNode->removeChildNode(texNode);
            delete texNode;
        }
        return rootNode;
    }

    if (!texNode) {
        texNode = new QSGSimpleTextureNode();
        texNode->setOwnsTexture(true);
        texNode->setFiltering(QSGTexture::Linear);
        rootNode->appendChildNode(texNode);
        dirty = true;
    }

    if (dirty) {
        QSGTexture *texture = window()->createTextureFromImage(*frame, QQuickWindow::TextureIsOpaque);
        if (texture) {
            texNode->setTexture(texture);
        }
    }

    const qreal imgW = frame->width();
    const qreal imgH = frame->height();
    const qreal itemW = bounds.width();
    const qreal itemH = bounds.height();

    if (imgW <= 0 || imgH <= 0 || itemW <= 0 || itemH <= 0) {
        return rootNode;
    }

    const qreal imgAspect = imgW / imgH;
    const qreal itemAspect = itemW / itemH;

    if (m_fillMode == Stretch) {
        texNode->setRect(bounds);
        texNode->setSourceRect(QRectF(0, 0, imgW, imgH));
    } else if (m_fillMode == Fit) {
        qreal drawW = itemW;
        qreal drawH = itemH;
        if (imgAspect > itemAspect) {
            drawH = itemW / imgAspect;
        } else {
            drawW = itemH * imgAspect;
        }
        const qreal dx = (itemW - drawW) * 0.5;
        const qreal dy = (itemH - drawH) * 0.5;
        texNode->setRect(QRectF(dx, dy, drawW, drawH));
        texNode->setSourceRect(QRectF(0, 0, imgW, imgH));
    } else {
        // FillCrop (default): fill entire output, crop overflow symmetrically
        texNode->setRect(bounds);
        if (imgAspect > itemAspect) {
            const qreal cropW = imgH * itemAspect;
            const qreal sx = (imgW - cropW) * 0.5;
            texNode->setSourceRect(QRectF(sx, 0, cropW, imgH));
        } else {
            const qreal cropH = imgW / itemAspect;
            const qreal sy = (imgH - cropH) * 0.5;
            texNode->setSourceRect(QRectF(0, sy, imgW, cropH));
        }
    }

    return rootNode;
}
