#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

struct Nv12Frame {
    std::vector<uint8_t> y;  // W * H (R8)
    std::vector<uint8_t> uv; // (W/2) * (H/2) * 2 (RG8)
    int width = 0;
    int height = 0;
    bool fullRange = false;
    bool bt709 = true;
    uint64_t serial = 0;

    bool isValid() const {
        return width > 0 && height > 0 && !y.empty() && !uv.empty();
    }
};

struct VideoMetadata {
    int width = 0;
    int height = 0;
    double fps = 0.0;
    QString decoderName;
    QString error;
};

using FrameCallback = std::function<void(std::shared_ptr<const Nv12Frame>)>;
using MetaCallback = std::function<void(const VideoMetadata &)>;

class SharedDecoder : public std::enable_shared_from_this<SharedDecoder> {
public:
    explicit SharedDecoder(QString path);
    ~SharedDecoder();

    uint64_t subscribe(bool paused, double rate, FrameCallback onFrame, MetaCallback onMeta);
    void unsubscribe(uint64_t id);
    void setPaused(uint64_t id, bool paused);
    void setPlaybackRate(uint64_t id, double rate);

    bool hasSubscribers() const;
    QString path() const { return m_path; }

private:
    struct Subscriber {
        bool paused = false;
        double rate = 1.0;
        bool deliveredAnyFrame = false;
        FrameCallback onFrame;
        MetaCallback onMeta;
    };

    void run();
    bool anyActiveLocked() const;
    double effectiveRateLocked() const;
    void broadcastFrame(const std::shared_ptr<const Nv12Frame> &frame);
    void broadcastMeta(const VideoMetadata &meta);

    QString m_path;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::unordered_map<uint64_t, Subscriber> m_subscribers;
    uint64_t m_nextId = 1;
    std::atomic<bool> m_stop{false};
    std::shared_ptr<const Nv12Frame> m_lastFrame;
    VideoMetadata m_meta;
    bool m_hasMeta = false;
    std::thread m_thread;
};

class SharedDecoderPool {
public:
    static SharedDecoderPool &instance();

    std::shared_ptr<SharedDecoder> acquire(const QString &path);
    void pruneUnused(const QString &path);

private:
    SharedDecoderPool() = default;

    std::mutex m_mutex;
    std::unordered_map<QString, std::weak_ptr<SharedDecoder>> m_decoders;
};
