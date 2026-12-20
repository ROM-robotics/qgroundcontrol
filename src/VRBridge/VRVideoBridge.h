#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include <QtCore/QMetaObject>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QVector>
#include <QtGui/QImage>
#include <QtMultimedia/QVideoFrame>
#include <QtMultimedia/QVideoSink>

class QThread;
class VRVideoShmWorker;

// Shared-memory wire layout shared with meta_vr_qgcs/src/video/SharedMemoryLayout.hh.
// Keep fields, sizes and offsets identical on both sides.
namespace qgc_vr_shm
{
inline constexpr uint32_t kMagic = 0x51475652u;  // QGVR
inline constexpr uint32_t kVersion = 1u;
inline constexpr uint32_t kSlotCount = 3u;
inline constexpr uint32_t kMaxWidth = 4096u;
inline constexpr uint32_t kMaxHeight = 4096u;
inline constexpr uint64_t kSlotBytes =
    static_cast<uint64_t>(kMaxWidth) * static_cast<uint64_t>(kMaxHeight) * 4u;
inline constexpr uint64_t kHeaderSize = 4096u;
inline constexpr uint32_t kPixelFormatRgba8888 = 1u;

struct SlotHeader
{
    uint64_t sequence;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t pixelFormat;
    uint64_t timestampNs;
    uint8_t reserved[32];
};

struct Header
{
    uint64_t latestSequence;
    uint64_t latestTimestampNs;
    uint64_t slotBytes;
    uint32_t magic;
    uint32_t version;
    uint32_t headerSize;
    uint32_t slotCount;
    uint32_t latestSlot;
    uint32_t writerPid;
    uint32_t writerActive;
    uint32_t pixelFormat;
    uint32_t frameWidth;
    uint32_t frameHeight;
    SlotHeader frameSlots[kSlotCount];
};

static_assert(sizeof(SlotHeader) == 64, "SlotHeader wire size changed");
static_assert(sizeof(Header) == 256, "Header wire size changed");
static_assert(offsetof(Header, frameSlots) == 64, "Header slots offset changed");
static_assert(kHeaderSize >= sizeof(Header), "header area too small");

// Optional overlay extension inside the 4096-byte header area. Keep identical
// to meta_vr_qgcs/src/video/SharedMemoryLayout.hh.
inline constexpr uint64_t kOverlayOffset = 512u;
inline constexpr uint32_t kOverlayMagic = 0x594C564Fu;  // OVLY
inline constexpr uint32_t kOverlayVersion = 1u;
inline constexpr uint32_t kMaxDetections = 64u;
inline constexpr uint32_t kOverlayFlagRunning = 1u << 0;
inline constexpr uint32_t kOverlayFlagTracking = 1u << 1;
inline constexpr uint32_t kOverlayFlagTrackingLost = 1u << 2;
inline constexpr uint32_t kOverlayFlagCaught = 1u << 3;

struct Box
{
    float x;
    float y;
    float width;
    float height;
    float confidence;
    int32_t classId;
};

struct OverlayHeader
{
    uint32_t magic;
    uint32_t version;
    uint64_t sequence;
    uint64_t frameSequence;
    uint32_t imageWidth;
    uint32_t imageHeight;
    uint32_t flags;
    uint32_t detectionCount;
    Box trackedBox;
    Box detections[kMaxDetections];
};

inline constexpr uint64_t kTriggerOffset = 3072u;
inline constexpr uint32_t kTriggerMagic = 0x54524756u;  // TRGV

struct TriggerRequest
{
    uint64_t sequence;
    uint64_t requestId;
    uint64_t frameSequence;
    uint32_t magic;
    uint32_t reserved0;
    Box box;
};

static_assert(sizeof(Box) == 24, "Box wire size changed");
static_assert(sizeof(OverlayHeader) == 1600, "OverlayHeader wire size changed");
static_assert(sizeof(TriggerRequest) == 56, "TriggerRequest wire size changed");
static_assert(kOverlayOffset + sizeof(OverlayHeader) <= kTriggerOffset,
              "overlay header overlaps trigger mailbox");
static_assert(kTriggerOffset + sizeof(TriggerRequest) <= kHeaderSize,
              "trigger mailbox exceeds shared-memory header area");

inline OverlayHeader* overlayAt(void* headerArea)
{
    return reinterpret_cast<OverlayHeader*>(
        static_cast<uint8_t*>(headerArea) + kOverlayOffset);
}

inline const OverlayHeader* overlayAt(const void* headerArea)
{
    return reinterpret_cast<const OverlayHeader*>(
        static_cast<const uint8_t*>(headerArea) + kOverlayOffset);
}

inline TriggerRequest* triggerAt(void* headerArea)
{
    return reinterpret_cast<TriggerRequest*>(
        static_cast<uint8_t*>(headerArea) + kTriggerOffset);
}

inline const TriggerRequest* triggerAt(const void* headerArea)
{
    return reinterpret_cast<const TriggerRequest*>(
        static_cast<const uint8_t*>(headerArea) + kTriggerOffset);
}
}

/// \brief Mirrors the active QGC Video View into a shared-memory ring buffer.
///
/// QML video outputs register their QVideoSink; the most recently registered
/// active sink is published whenever VR is running in "QGC Video View" mode.
/// CPU pixel conversion runs on the GUI thread so the QVideoFrame is released
/// immediately; image transforms and shared-memory copies run on a worker.
class VRVideoBridge : public QObject
{
    Q_OBJECT

public:
    explicit VRVideoBridge(QObject* parent = nullptr);
    ~VRVideoBridge() override;

    struct OverlayBox
    {
        float x = 0.0f;
        float y = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
        float confidence = 0.0f;
        qint32 classId = -1;
    };

    struct VisionOverlay
    {
        bool running = false;
        bool tracking = false;
        bool trackingLost = false;
        bool caught = false;
        quint64 frameSequence = 0;
        int imageWidth = 0;
        int imageHeight = 0;
        QVector<OverlayBox> detections;
        bool hasTrackedBox = false;
        OverlayBox trackedBox;
    };

    struct SelectionRequest
    {
        quint64 requestId = 0;
        quint64 frameSequence = 0;
        float x = 0.0f;
        float y = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
    };

    bool start(const QString& shmPath, QString* error = nullptr);
    void stop();
    bool isPublishing() const { return _publishing; }
    QString shmPath() const { return _shmPath; }

    // Publishes QGC's current BYN detection/tracker state for the VR overlay.
    void publishVisionOverlay(const VisionOverlay& overlay);
    // Consumes a new box-trigger request written by the VR companion.
    bool takeSelectionRequest(SelectionRequest* request);

    void setVideoSink(QObject* videoSink, QObject* owner);
    void releaseVideoSink(QObject* owner);

private slots:
    void _onVideoFrameChanged(const QVideoFrame& frame);
    void _onWorkerFrameWritten(quint64 id);

private:
    friend class VRVideoShmWorker;

    struct SinkRegistration
    {
        QPointer<QObject> owner;
        QPointer<QVideoSink> sink;
    };

    QVideoSink* _activeSink() const;
    void _updateSinkConnection();
    void _disconnectSink();
    bool _submitFrame(const QVideoFrame& frame);
    void _cleanupMapping();

    QVector<SinkRegistration> _sinks;
    QPointer<QVideoSink> _connectedSink;
    QMetaObject::Connection _frameConnection;

    QThread* _thread = nullptr;
    VRVideoShmWorker* _worker = nullptr;
    void* _mapping = nullptr;
    uint64_t _mappingSize = 0;
    int _fd = -1;
    QString _shmPath;

    bool _publishing = false;
    bool _frameInFlight = false;
    quint64 _nextFrameId = 0;
    quint64 _inFlightId = 0;

    std::atomic<int> _lastRotation{0};
    std::atomic<bool> _lastMirrored{false};
    uint64_t _overlaySequence = 0;
    quint64 _lastSelectionRequestId = 0;
};
