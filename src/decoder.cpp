#include "decoder.h"

#include <QFileInfo>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

namespace {

using Clock = std::chrono::steady_clock;

QString normalizePath(const QString &raw) {
    QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QStringLiteral("file://"))) {
        return QUrl(trimmed).toLocalFile();
    }
    return trimmed;
}

struct HwState {
    AVBufferRef *deviceCtx = nullptr;
    AVPixelFormat hwPixFmt = AV_PIX_FMT_NONE;
    QString name;

    ~HwState() {
        if (deviceCtx) {
            av_buffer_unref(&deviceCtx);
        }
    }
};

AVPixelFormat getHwFormatCallback(AVCodecContext *ctx, const AVPixelFormat *pixFmts) {
    auto *hw = static_cast<HwState *>(ctx->opaque);
    if (!hw || hw->hwPixFmt == AV_PIX_FMT_NONE) {
        return pixFmts[0];
    }
    for (const AVPixelFormat *p = pixFmts; *p != AV_PIX_FMT_NONE; ++p) {
        if (*p == hw->hwPixFmt) {
            return *p;
        }
    }
    return pixFmts[0];
}

bool tryInitHardware(AVCodecContext *codecCtx, const AVCodec *codec, HwState &hw) {
    static constexpr AVHWDeviceType kCandidates[] = {
        AV_HWDEVICE_TYPE_CUDA,
        AV_HWDEVICE_TYPE_VAAPI,
        AV_HWDEVICE_TYPE_VULKAN,
    };

    for (AVHWDeviceType type : kCandidates) {
        AVPixelFormat foundFmt = AV_PIX_FMT_NONE;
        for (int i = 0;; ++i) {
            const AVCodecHWConfig *cfg = avcodec_get_hw_config(codec, i);
            if (!cfg) {
                break;
            }
            if ((cfg->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) && cfg->device_type == type) {
                foundFmt = cfg->pix_fmt;
                break;
            }
        }
        if (foundFmt == AV_PIX_FMT_NONE) {
            continue;
        }

        AVBufferRef *dev = nullptr;
        if (av_hwdevice_ctx_create(&dev, type, nullptr, nullptr, 0) == 0 && dev) {
            hw.deviceCtx = dev;
            hw.hwPixFmt = foundFmt;
            const char *typeName = av_hwdevice_get_type_name(type);
            hw.name = typeName ? QString::fromLatin1(typeName).toUpper() : QStringLiteral("HW");
            codecCtx->hw_device_ctx = av_buffer_ref(dev);
            codecCtx->opaque = &hw;
            codecCtx->get_format = getHwFormatCallback;
            return true;
        }
    }
    return false;
}

inline void copyPackedPlane(uint8_t * __restrict dst, const uint8_t * __restrict src,
                            int srcStride, int rowBytes, int height) {
    if (srcStride == rowBytes) {
        std::memcpy(dst, src, static_cast<size_t>(rowBytes) * height);
        return;
    }
    for (int row = 0; row < height; ++row) {
        std::memcpy(dst + static_cast<size_t>(row) * rowBytes,
                    src + static_cast<size_t>(row) * srcStride,
                    static_cast<size_t>(rowBytes));
    }
}

inline void interleaveUV(uint8_t * __restrict dstUV,
                         const uint8_t * __restrict srcU, int uStride,
                         const uint8_t * __restrict srcV, int vStride,
                         int chromaW, int chromaH) {
    for (int row = 0; row < chromaH; ++row) {
        const uint8_t * __restrict u = srcU + static_cast<size_t>(row) * uStride;
        const uint8_t * __restrict v = srcV + static_cast<size_t>(row) * vStride;
        uint8_t * __restrict d = dstUV + static_cast<size_t>(row) * chromaW * 2;
        for (int x = 0; x < chromaW; ++x) {
            d[2 * x] = u[x];
            d[2 * x + 1] = v[x];
        }
    }
}

} // namespace

SharedDecoder::SharedDecoder(QString path)
    : m_path(normalizePath(path)) {
    m_thread = std::thread([this]() { run(); });
}

SharedDecoder::~SharedDecoder() {
    m_stop.store(true, std::memory_order_release);
    m_cv.notify_all();
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

uint64_t SharedDecoder::subscribe(bool paused, double rate, FrameCallback onFrame, MetaCallback onMeta) {
    uint64_t id = 0;
    std::shared_ptr<const Nv12Frame> cachedFrame;
    VideoMetadata cachedMeta;
    bool hasMeta = false;
    FrameCallback initialFrameCb;
    MetaCallback initialMetaCb;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        id = m_nextId++;
        initialFrameCb = onFrame;
        initialMetaCb = onMeta;
        cachedFrame = m_lastFrame;
        cachedMeta = m_meta;
        hasMeta = m_hasMeta;
        m_subscribers.emplace(id, Subscriber{
            paused,
            std::clamp(rate, 0.1, 4.0),
            static_cast<bool>(cachedFrame),
            std::move(onFrame),
            std::move(onMeta)
        });
    }
    m_cv.notify_all();

    if (hasMeta && initialMetaCb) {
        initialMetaCb(cachedMeta);
    }
    if (cachedFrame && initialFrameCb) {
        initialFrameCb(cachedFrame);
    }
    return id;
}

void SharedDecoder::unsubscribe(uint64_t id) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_subscribers.erase(id);
    }
    m_cv.notify_all();
}

void SharedDecoder::setPaused(uint64_t id, bool paused) {
    FrameCallback resumeCb;
    std::shared_ptr<const Nv12Frame> cachedFrame;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_subscribers.find(id);
        if (it != m_subscribers.end()) {
            it->second.paused = paused;
            if (!paused && m_lastFrame && it->second.onFrame) {
                resumeCb = it->second.onFrame;
                cachedFrame = m_lastFrame;
                it->second.deliveredAnyFrame = true;
            }
        }
    }
    m_cv.notify_all();
    if (resumeCb && cachedFrame) {
        resumeCb(cachedFrame);
    }
}

void SharedDecoder::setPlaybackRate(uint64_t id, double rate) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_subscribers.find(id);
        if (it != m_subscribers.end()) {
            it->second.rate = std::clamp(rate, 0.1, 4.0);
        }
    }
    m_cv.notify_all();
}

bool SharedDecoder::hasSubscribers() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return !m_subscribers.empty();
}

bool SharedDecoder::anyActiveLocked() const {
    for (const auto &[id, sub] : m_subscribers) {
        if (!sub.paused) {
            return true;
        }
    }
    return false;
}

double SharedDecoder::effectiveRateLocked() const {
    for (const auto &[id, sub] : m_subscribers) {
        if (!sub.paused) {
            return sub.rate;
        }
    }
    return 1.0;
}

void SharedDecoder::broadcastFrame(const std::shared_ptr<const Nv12Frame> &frame) {
    std::vector<FrameCallback> callbacks;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_lastFrame = frame;
        callbacks.reserve(m_subscribers.size());
        for (auto &[id, sub] : m_subscribers) {
            if ((!sub.paused || !sub.deliveredAnyFrame) && sub.onFrame) {
                sub.deliveredAnyFrame = true;
                callbacks.push_back(sub.onFrame);
            }
        }
    }
    for (auto &cb : callbacks) {
        cb(frame);
    }
}

void SharedDecoder::broadcastMeta(const VideoMetadata &meta) {
    std::vector<MetaCallback> callbacks;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_meta = meta;
        m_hasMeta = true;
        callbacks.reserve(m_subscribers.size());
        for (const auto &[id, sub] : m_subscribers) {
            if (sub.onMeta) {
                callbacks.push_back(sub.onMeta);
            }
        }
    }
    for (auto &cb : callbacks) {
        cb(meta);
    }
}

void SharedDecoder::run() {
    auto reportError = [this](const QString &msg) {
        VideoMetadata meta;
        meta.error = msg;
        broadcastMeta(meta);
    };

    if (m_path.isEmpty() || !QFileInfo::exists(m_path)) {
        reportError(QStringLiteral("Video file not found"));
        return;
    }

    AVFormatContext *fmtCtx = nullptr;
    const QByteArray pathBytes = m_path.toUtf8();
    if (avformat_open_input(&fmtCtx, pathBytes.constData(), nullptr, nullptr) < 0 || !fmtCtx) {
        reportError(QStringLiteral("Failed to open video file"));
        return;
    }

    auto cleanupFmt = [&]() {
        if (fmtCtx) {
            avformat_close_input(&fmtCtx);
        }
    };

    if (avformat_find_stream_info(fmtCtx, nullptr) < 0) {
        cleanupFmt();
        reportError(QStringLiteral("Failed to read stream info"));
        return;
    }

    const AVCodec *codec = nullptr;
    const int videoStream = av_find_best_stream(fmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (videoStream < 0 || !codec) {
        cleanupFmt();
        reportError(QStringLiteral("No supported video stream found"));
        return;
    }

    AVStream *stream = fmtCtx->streams[videoStream];
    AVCodecContext *codecCtx = avcodec_alloc_context3(codec);
    if (!codecCtx) {
        cleanupFmt();
        reportError(QStringLiteral("Failed to allocate decoder context"));
        return;
    }

    auto cleanupAll = [&]() {
        avcodec_free_context(&codecCtx);
        cleanupFmt();
    };

    if (avcodec_parameters_to_context(codecCtx, stream->codecpar) < 0) {
        cleanupAll();
        reportError(QStringLiteral("Failed to copy codec parameters"));
        return;
    }

    HwState hw;
    bool usingHw = tryInitHardware(codecCtx, codec, hw);
    if (!usingHw) {
        codecCtx->thread_count = 0;
        codecCtx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
    }

    if (avcodec_open2(codecCtx, codec, nullptr) < 0) {
        if (usingHw) {
            avcodec_free_context(&codecCtx);
            codecCtx = avcodec_alloc_context3(codec);
            avcodec_parameters_to_context(codecCtx, stream->codecpar);
            codecCtx->thread_count = 0;
            codecCtx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
            usingHw = false;
            if (avcodec_open2(codecCtx, codec, nullptr) < 0) {
                cleanupAll();
                reportError(QStringLiteral("Failed to open video decoder"));
                return;
            }
        } else {
            cleanupAll();
            reportError(QStringLiteral("Failed to open video decoder"));
            return;
        }
    }

    double fps = av_q2d(av_guess_frame_rate(fmtCtx, stream, nullptr));
    if (!std::isfinite(fps) || fps <= 0.0 || fps > 240.0) {
        fps = 30.0;
    }

    VideoMetadata meta;
    meta.width = codecCtx->width;
    meta.height = codecCtx->height;
    meta.fps = fps;
    meta.decoderName = usingHw
        ? QStringLiteral("%1 (%2)").arg(hw.name, QString::fromLatin1(codec->name))
        : QStringLiteral("CPU (%1)").arg(QString::fromLatin1(codec->name));
    broadcastMeta(meta);

    AVPacket *pkt = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    AVFrame *swFrame = av_frame_alloc();
    SwsContext *swsCtx = nullptr;
    int swsW = 0;
    int swsH = 0;
    AVPixelFormat swsFmt = AV_PIX_FMT_NONE;

    const double timeBase = av_q2d(stream->time_base);
    const double defaultFrameDur = 1.0 / fps;

    bool haveTiming = false;
    double basePts = 0.0;
    Clock::time_point baseWall = Clock::now();
    double lastRate = 1.0;

    bool firstFrameDelivered = false;
    uint64_t frameSerial = 1;

    while (!m_stop.load(std::memory_order_acquire)) {
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            if (firstFrameDelivered && !anyActiveLocked()) {
                m_cv.wait(lock, [this]() {
                    return m_stop.load(std::memory_order_acquire) || anyActiveLocked();
                });
                haveTiming = false;
                if (m_stop.load(std::memory_order_acquire)) {
                    break;
                }
            }
        }

        const int readRes = av_read_frame(fmtCtx, pkt);
        if (readRes == AVERROR_EOF) {
            av_seek_frame(fmtCtx, videoStream, 0, AVSEEK_FLAG_BACKWARD);
            avcodec_flush_buffers(codecCtx);
            haveTiming = false;
            continue;
        }
        if (readRes < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            continue;
        }

        if (pkt->stream_index != videoStream) {
            av_packet_unref(pkt);
            continue;
        }

        if (avcodec_send_packet(codecCtx, pkt) < 0) {
            av_packet_unref(pkt);
            continue;
        }
        av_packet_unref(pkt);

        while (!m_stop.load(std::memory_order_acquire)) {
            const int recvRes = avcodec_receive_frame(codecCtx, frame);
            if (recvRes == AVERROR(EAGAIN) || recvRes == AVERROR_EOF) {
                break;
            }
            if (recvRes < 0) {
                break;
            }

            AVFrame *src = frame;
            if (usingHw && frame->format == hw.hwPixFmt) {
                if (av_hwframe_transfer_data(swFrame, frame, 0) < 0) {
                    av_frame_unref(frame);
                    continue;
                }
                swFrame->best_effort_timestamp = frame->best_effort_timestamp;
                swFrame->color_range = frame->color_range;
                swFrame->colorspace = frame->colorspace;
                src = swFrame;
            }

            const int w = src->width;
            const int h = src->height;
            const int cw = (w + 1) / 2;
            const int ch = (h + 1) / 2;
            const auto srcFmt = static_cast<AVPixelFormat>(src->format);

            auto nv12 = std::make_shared<Nv12Frame>();
            nv12->width = w;
            nv12->height = h;
            nv12->fullRange = (src->color_range == AVCOL_RANGE_JPEG);
            nv12->bt709 = (src->colorspace == AVCOL_SPC_BT709) ||
                          (src->colorspace == AVCOL_SPC_UNSPECIFIED && h >= 720);
            nv12->serial = frameSerial++;
            nv12->y.resize(static_cast<size_t>(w) * h);
            nv12->uv.resize(static_cast<size_t>(cw) * ch * 2);

            if (srcFmt == AV_PIX_FMT_NV12) {
                // Zero-conversion fast path directly from NVDEC / VA-API NV12
                copyPackedPlane(nv12->y.data(), src->data[0], src->linesize[0], w, h);
                copyPackedPlane(nv12->uv.data(), src->data[1], src->linesize[1], cw * 2, ch);
            } else if (srcFmt == AV_PIX_FMT_YUV420P || srcFmt == AV_PIX_FMT_YUVJ420P) {
                if (srcFmt == AV_PIX_FMT_YUVJ420P) {
                    nv12->fullRange = true;
                }
                copyPackedPlane(nv12->y.data(), src->data[0], src->linesize[0], w, h);
                interleaveUV(nv12->uv.data(), src->data[1], src->linesize[1],
                             src->data[2], src->linesize[2], cw, ch);
            } else {
                if (!swsCtx || swsW != w || swsH != h || swsFmt != srcFmt) {
                    if (swsCtx) {
                        sws_freeContext(swsCtx);
                    }
                    swsCtx = sws_getContext(
                        w, h, srcFmt,
                        w, h, AV_PIX_FMT_NV12,
                        SWS_FAST_BILINEAR, nullptr, nullptr, nullptr
                    );
                    swsW = w;
                    swsH = h;
                    swsFmt = srcFmt;
                }
                if (swsCtx) {
                    uint8_t *dstData[4] = { nv12->y.data(), nv12->uv.data(), nullptr, nullptr };
                    int dstLinesize[4] = { w, cw * 2, 0, 0 };
                    sws_scale(swsCtx, src->data, src->linesize, 0, h, dstData, dstLinesize);
                }
            }

            double rate = 1.0;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                rate = effectiveRateLocked();
            }

            double ptsSec = (src->best_effort_timestamp != AV_NOPTS_VALUE)
                ? static_cast<double>(src->best_effort_timestamp) * timeBase
                : (haveTiming ? basePts + defaultFrameDur : 0.0);

            if (!haveTiming || std::abs(rate - lastRate) > 0.001) {
                basePts = ptsSec;
                baseWall = Clock::now();
                lastRate = rate;
                haveTiming = true;
            } else {
                const double deltaSec = (ptsSec - basePts) / rate;
                if (deltaSec > 0.0 && deltaSec < 5.0) {
                    const auto target = baseWall + std::chrono::duration_cast<Clock::duration>(
                        std::chrono::duration<double>(deltaSec));
                    std::unique_lock<std::mutex> lock(m_mutex);
                    m_cv.wait_until(lock, target, [this]() {
                        return m_stop.load(std::memory_order_acquire);
                    });
                } else if (deltaSec < -0.5 || deltaSec >= 5.0) {
                    basePts = ptsSec;
                    baseWall = Clock::now();
                }
            }

            if (!m_stop.load(std::memory_order_acquire)) {
                broadcastFrame(nv12);
                firstFrameDelivered = true;
            }

            if (src == swFrame) {
                av_frame_unref(swFrame);
            }
            av_frame_unref(frame);
        }
    }

    if (swsCtx) {
        sws_freeContext(swsCtx);
    }
    av_frame_free(&swFrame);
    av_frame_free(&frame);
    av_packet_free(&pkt);
    cleanupAll();
}

SharedDecoderPool &SharedDecoderPool::instance() {
    static SharedDecoderPool pool;
    return pool;
}

std::shared_ptr<SharedDecoder> SharedDecoderPool::acquire(const QString &rawPath) {
    const QString path = normalizePath(rawPath);
    if (path.isEmpty()) {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_decoders.find(path);
    if (it != m_decoders.end()) {
        if (auto existing = it->second.lock()) {
            return existing;
        }
    }
    auto created = std::make_shared<SharedDecoder>(path);
    m_decoders[path] = created;
    return created;
}

void SharedDecoderPool::pruneUnused(const QString &rawPath) {
    const QString path = normalizePath(rawPath);
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_decoders.find(path);
    if (it != m_decoders.end() && it->second.expired()) {
        m_decoders.erase(it);
    }
}
