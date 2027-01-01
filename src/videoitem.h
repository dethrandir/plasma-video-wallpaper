#pragma once

#include "decoder.h"

#include <QColor>
#include <QImage>
#include <QQuickItem>
#include <QString>

#include <memory>
#include <mutex>

class VideoWallpaperItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(double playbackRate READ playbackRate WRITE setPlaybackRate NOTIFY playbackRateChanged)
    Q_PROPERTY(int fillMode READ fillMode WRITE setFillMode NOTIFY fillModeChanged)
    Q_PROPERTY(QColor backgroundColor READ backgroundColor WRITE setBackgroundColor NOTIFY backgroundColorChanged)

    Q_PROPERTY(int videoWidth READ videoWidth NOTIFY metadataChanged)
    Q_PROPERTY(int videoHeight READ videoHeight NOTIFY metadataChanged)
    Q_PROPERTY(double videoFps READ videoFps NOTIFY metadataChanged)
    Q_PROPERTY(QString decoderName READ decoderName NOTIFY metadataChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY metadataChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged)
    Q_PROPERTY(bool showingDesktop READ showingDesktop NOTIFY showingDesktopChanged)
    Q_PROPERTY(bool screenLocked READ screenLocked NOTIFY screenLockedChanged)

public:
    enum FillMode {
        FillCrop = 0,
        Fit = 1,
        Stretch = 2,
    };
    Q_ENUM(FillMode)

    explicit VideoWallpaperItem(QQuickItem *parent = nullptr);
    ~VideoWallpaperItem() override;

    QString source() const { return m_source; }
    void setSource(const QString &source);

    bool paused() const { return m_paused; }
    void setPaused(bool paused);

    double playbackRate() const { return m_playbackRate; }
    void setPlaybackRate(double rate);

    int fillMode() const { return m_fillMode; }
    void setFillMode(int mode);

    QColor backgroundColor() const { return m_backgroundColor; }
    void setBackgroundColor(const QColor &color);

    int videoWidth() const { return m_meta.width; }
    int videoHeight() const { return m_meta.height; }
    double videoFps() const { return m_meta.fps; }
    QString decoderName() const { return m_meta.decoderName; }
    QString errorMessage() const { return m_meta.error; }
    bool hasFrame() const { return m_hasFrame; }
    bool showingDesktop() const { return m_showingDesktop; }
    bool screenLocked() const { return m_screenLocked; }

signals:
    void sourceChanged();
    void pausedChanged();
    void playbackRateChanged();
    void fillModeChanged();
    void backgroundColorChanged();
    void metadataChanged();
    void hasFrameChanged();
    void showingDesktopChanged();
    void screenLockedChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private slots:
    void onShowingDesktopChanged(bool showing);
    void onScreenSaverActiveChanged(bool active);

private:
    void initSessionMonitors();
    void attachDecoder();
    void detachDecoder();
    void onFrameReceived(std::shared_ptr<const QImage> frame);
    void onMetaReceived(const VideoMetadata &meta);

    QString m_source;
    bool m_paused = false;
    double m_playbackRate = 1.0;
    int m_fillMode = FillCrop;
    QColor m_backgroundColor = Qt::black;

    std::shared_ptr<SharedDecoder> m_decoder;
    uint64_t m_subId = 0;

    std::mutex m_frameMutex;
    std::shared_ptr<const QImage> m_pendingFrame;
    bool m_frameDirty = false;
    bool m_hasFrame = false;
    bool m_showingDesktop = false;
    bool m_screenLocked = false;
    VideoMetadata m_meta;
};
