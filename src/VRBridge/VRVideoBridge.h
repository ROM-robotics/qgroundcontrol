#pragma once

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
}

/// \brief Mirrors the active QGC Video View into a shared-memory ring buffer.
///
/// QML video outputs register their QVideoSink; the most recently registered
/// active sink is published whenever VR is running in "QGC Video View" mode.
/// Frame conversion/copy runs on a worker thread so the GUI thread is not
/// blocked by large video frames.
class VRVideoBridge : public QObject
{
    Q_OBJECT

public:
    explicit VRVideoBridge(QObject* parent = nullptr);
    ~VRVideoBridge() override;

    bool start(const QString& shmPath, QString* error = nullptr);
    void stop();
    bool isPublishing() const { return _publishing; }
    QString shmPath() const { return _shmPath; }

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
    bool _hasPending = false;
    QVideoFrame _pendingFrame;
    quint64 _nextFrameId = 0;
    quint64 _inFlightId = 0;
};
