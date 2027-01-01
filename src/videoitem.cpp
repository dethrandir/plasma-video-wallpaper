#include "videoitem.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QMetaObject>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPointer>
#include <QQuickWindow>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGSimpleRectNode>
#include <QSGTexture>
#include <QtQuick/qsgtexture_platform.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_RG8
#define GL_RG8 0x822B
#endif
#ifndef GL_RED
#define GL_RED 0x1903
#endif
#ifndef GL_RG
#define GL_RG 0x8227
#endif

namespace {

class Nv12MaterialShader : public QSGMaterialShader {
public:
    Nv12MaterialShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/shaders/yuv.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/shaders/yuv.frag.qsb"));
    }

    bool updateUniformData(RenderState &state, QSGMaterial *newMaterial, QSGMaterial *) override;
    void updateSampledImage(RenderState &state, int binding, QSGTexture **texture,
                            QSGMaterial *newMaterial, QSGMaterial *) override;
};

class Nv12Material : public QSGMaterial {
public:
    ~Nv12Material() override {
        releaseTextures();
    }

    QSGMaterialType *type() const override {
        static QSGMaterialType s_type;
        return &s_type;
    }

    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override {
        return new Nv12MaterialShader();
    }

    int compare(const QSGMaterial *other) const override {
        if (this == other) {
            return 0;
        }
        return this < other ? -1 : 1;
    }

    void releaseTextures() {
        delete sgTexY;
        delete sgTexUV;
        sgTexY = nullptr;
        sgTexUV = nullptr;
        if (auto *ctx = QOpenGLContext::currentContext()) {
            auto *gl = ctx->functions();
            if (glTexY) {
                gl->glDeleteTextures(1, &glTexY);
            }
            if (glTexUV) {
                gl->glDeleteTextures(1, &glTexUV);
            }
        }
        glTexY = 0;
        glTexUV = 0;
        texW = 0;
        texH = 0;
    }

    bool uploadFrame(QQuickWindow *win, const Nv12Frame &frame) {
        auto *ctx = QOpenGLContext::currentContext();
        if (!ctx || !win) {
            return false;
        }
        auto *gl = ctx->functions();

        const int w = frame.width;
        const int h = frame.height;
        const int cw = (w + 1) / 2;
        const int ch = (h + 1) / 2;

        gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

        if (texW != w || texH != h || !sgTexY || !sgTexUV) {
            releaseTextures();

            gl->glGenTextures(1, &glTexY);
            gl->glBindTexture(GL_TEXTURE_2D, glTexY);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, frame.y.data());

            gl->glGenTextures(1, &glTexUV);
            gl->glBindTexture(GL_TEXTURE_2D, glTexUV);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, cw, ch, 0, GL_RG, GL_UNSIGNED_BYTE, frame.uv.data());

            gl->glBindTexture(GL_TEXTURE_2D, 0);

            sgTexY = QNativeInterface::QSGOpenGLTexture::fromNative(
                glTexY, win, QSize(w, h), QQuickWindow::TextureIsOpaque);
            sgTexUV = QNativeInterface::QSGOpenGLTexture::fromNative(
                glTexUV, win, QSize(cw, ch), QQuickWindow::TextureIsOpaque);

            if (!sgTexY || !sgTexUV) {
                releaseTextures();
                return false;
            }
            sgTexY->setFiltering(QSGTexture::Linear);
            sgTexUV->setFiltering(QSGTexture::Linear);
            texW = w;
            texH = h;
        } else {
            // In-place DMA texture update: zero allocation, zero QImage conversion
            gl->glBindTexture(GL_TEXTURE_2D, glTexY);
            gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, frame.y.data());
            gl->glBindTexture(GL_TEXTURE_2D, glTexUV);
            gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, cw, ch, GL_RG, GL_UNSIGNED_BYTE, frame.uv.data());
            gl->glBindTexture(GL_TEXTURE_2D, 0);
        }

        isFullRange = frame.fullRange ? 1 : 0;
        isBt709 = frame.bt709 ? 1 : 0;
        uploadedSerial = frame.serial;
        return true;
    }

    void ensureUploaded() {
        if (pendingFrame && pendingFrame->isValid() &&
            (!sgTexY || !sgTexUV || uploadedSerial != pendingFrame->serial)) {
            uploadFrame(window, *pendingFrame);
        }
    }

    QPointer<QQuickWindow> window;
    std::shared_ptr<const Nv12Frame> pendingFrame;
    uint64_t uploadedSerial = 0;
    GLuint glTexY = 0;
    GLuint glTexUV = 0;
    QSGTexture *sgTexY = nullptr;
    QSGTexture *sgTexUV = nullptr;
    int texW = 0;
    int texH = 0;
    int isFullRange = 0;
    int isBt709 = 1;
};

bool Nv12MaterialShader::updateUniformData(RenderState &state, QSGMaterial *newMaterial, QSGMaterial *) {
    auto *mat = static_cast<Nv12Material *>(newMaterial);
    QByteArray *buf = state.uniformData();
    if (!buf || buf->size() < 76) {
        return false;
    }

    if (state.isMatrixDirty()) {
        const QMatrix4x4 m = state.combinedMatrix();
        std::memcpy(buf->data(), m.constData(), 64);
    }
    if (state.isOpacityDirty()) {
        const float opacity = state.opacity();
        std::memcpy(buf->data() + 64, &opacity, 4);
    }
    std::memcpy(buf->data() + 68, &mat->isFullRange, 4);
    std::memcpy(buf->data() + 72, &mat->isBt709, 4);
    return true;
}

void Nv12MaterialShader::updateSampledImage(RenderState &, int binding, QSGTexture **texture,
                                            QSGMaterial *newMaterial, QSGMaterial *) {
    auto *mat = static_cast<Nv12Material *>(newMaterial);
    mat->ensureUploaded();
    if (binding == 1) {
        *texture = mat->sgTexY;
    } else if (binding == 2) {
        *texture = mat->sgTexUV;
    } else {
        *texture = nullptr;
    }
}

} // namespace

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
        m_uploadedSerial = 0;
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
        [self](std::shared_ptr<const Nv12Frame> frame) {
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

void VideoWallpaperItem::onFrameReceived(std::shared_ptr<const Nv12Frame> frame) {
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_pendingFrame = std::move(frame);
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

    std::shared_ptr<const Nv12Frame> frame;
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        frame = m_pendingFrame;
    }

    auto *videoNode = static_cast<QSGGeometryNode *>(rootNode->firstChild());

    if (!frame || !frame->isValid()) {
        if (videoNode) {
            rootNode->removeChildNode(videoNode);
            delete videoNode;
        }
        return rootNode;
    }

    bool created = false;
    if (!videoNode) {
        videoNode = new QSGGeometryNode();
        auto *geom = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
        geom->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        videoNode->setGeometry(geom);
        videoNode->setFlag(QSGNode::OwnsGeometry, true);
        videoNode->setMaterial(new Nv12Material());
        videoNode->setFlag(QSGNode::OwnsMaterial, true);
        rootNode->appendChildNode(videoNode);
        created = true;
    }

    auto *mat = static_cast<Nv12Material *>(videoNode->material());
    mat->window = window();
    if (created || m_uploadedSerial != frame->serial) {
        mat->pendingFrame = frame;
        mat->isFullRange = frame->fullRange ? 1 : 0;
        mat->isBt709 = frame->bt709 ? 1 : 0;
        m_uploadedSerial = frame->serial;
        videoNode->markDirty(QSGNode::DirtyMaterial);
    }

    const qreal imgW = frame->width;
    const qreal imgH = frame->height;
    const qreal itemW = bounds.width();
    const qreal itemH = bounds.height();
    const qreal imgAspect = imgW / imgH;
    const qreal itemAspect = itemW / itemH;

    QRectF drawRect = bounds;
    QRectF uvRect(0.0, 0.0, 1.0, 1.0);

    if (m_fillMode == Fit) {
        qreal drawW = itemW;
        qreal drawH = itemH;
        if (imgAspect > itemAspect) {
            drawH = itemW / imgAspect;
        } else {
            drawW = itemH * imgAspect;
        }
        drawRect = QRectF((itemW - drawW) * 0.5, (itemH - drawH) * 0.5, drawW, drawH);
    } else if (m_fillMode == FillCrop) {
        if (imgAspect > itemAspect) {
            const qreal uvW = itemAspect / imgAspect;
            uvRect = QRectF((1.0 - uvW) * 0.5, 0.0, uvW, 1.0);
        } else {
            const qreal uvH = imgAspect / itemAspect;
            uvRect = QRectF(0.0, (1.0 - uvH) * 0.5, 1.0, uvH);
        }
    }

    QSGGeometry::updateTexturedRectGeometry(videoNode->geometry(), drawRect, uvRect);
    videoNode->markDirty(QSGNode::DirtyGeometry);

    return rootNode;
}
