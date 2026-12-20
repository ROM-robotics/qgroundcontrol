#include "VRVideoBridge.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <utility>

#include "VideoFrameCpuConvert.h"

#include <QtCore/QDebug>
#include <QtCore/QFile>
#include <QtCore/QThread>
#include <QtGui/QTransform>

#ifdef Q_OS_UNIX
#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "QGCLoggingCategory.h"

QGC_LOGGING_CATEGORY(VRVideoBridgeLog, "VRBridge.VideoBridge")

namespace {

uint64_t steadyNowNs()
{
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

VRVideoBridge::OverlayBox transformOverlayBox(VRVideoBridge::OverlayBox box,
                                               int rotation, bool mirrored)
{
    auto flipHorizontal = [&box]() {
        box.x = 1.0f - (box.x + box.width);
    };
    auto rotateClockwise90 = [&box]() {
        const float x = 1.0f - (box.y + box.height);
        const float y = box.x;
        const float width = box.height;
        const float height = box.width;
        box.x = x;
        box.y = y;
        box.width = width;
        box.height = height;
    };

    if (mirrored) {
        flipHorizontal();
    }
    int normalizedRotation = ((rotation % 360) + 360) % 360;
    const int steps = normalizedRotation / 90;
    for (int i = 0; i < steps; ++i) {
        rotateClockwise90();
    }
    return box;
}

VRVideoBridge::OverlayBox inverseTransformOverlayBox(
    VRVideoBridge::OverlayBox box, int rotation, bool mirrored)
{
    auto flipHorizontal = [&box]() {
        box.x = 1.0f - (box.x + box.width);
    };
    auto rotateClockwise90 = [&box]() {
        const float x = 1.0f - (box.y + box.height);
        const float y = box.x;
        const float width = box.height;
        const float height = box.width;
        box.x = x;
        box.y = y;
        box.width = width;
        box.height = height;
    };

    int normalizedRotation = ((rotation % 360) + 360) % 360;
    const int steps = normalizedRotation / 90;
    for (int i = 0; i < (4 - steps) % 4; ++i) {
        rotateClockwise90();
    }
    if (mirrored) {
        flipHorizontal();
    }
    return box;
}

}  // namespace

class VRVideoShmWorker : public QObject
{
public:
    VRVideoShmWorker(void* mapping, VRVideoBridge* owner)
        : _mapping(mapping)
        , _owner(owner)
        , _header(static_cast<qgc_vr_shm::Header*>(mapping))
    {}

    void writeFrame(quint64 id, QImage image, int rotation, bool mirrored)
    {
        if (mirrored) {
            QTransform transform;
            transform.scale(-1, 1);
            image = image.transformed(transform, Qt::FastTransformation);
        }
        if (rotation != 0) {
            QTransform transform;
            transform.rotate(rotation);
            image = image.transformed(transform, Qt::FastTransformation);
        }
        if (image.format() != QImage::Format_RGBA8888) {
            image = image.convertToFormat(QImage::Format_RGBA8888);
        }

        const uint32_t width = static_cast<uint32_t>(image.width());
        const uint32_t height = static_cast<uint32_t>(image.height());
        if (!image.isNull() && width > 0 && height > 0 &&
            width <= qgc_vr_shm::kMaxWidth &&
            height <= qgc_vr_shm::kMaxHeight) {
            if (_owner) {
                // Remember the orientation transform applied to the mirrored
                // frame so detection boxes can be mapped into the same space.
                _owner->_lastMirrored.store(mirrored, std::memory_order_release);
                _owner->_lastRotation.store(rotation, std::memory_order_release);
            }
            const uint32_t slotIndex = _hasWritten
                ? (_slotIndex + 1u) % qgc_vr_shm::kSlotCount
                : 0u;
            _slotIndex = slotIndex;
            _hasWritten = true;

            qgc_vr_shm::SlotHeader* slot = &_header->frameSlots[slotIndex];
            // Mark the slot invalid before touching its data so the reader
            // rejects a frame if it races with slot reuse.
            __atomic_store_n(&slot->sequence, uint64_t{0}, __ATOMIC_RELEASE);

            uint8_t* destination = static_cast<uint8_t*>(_mapping) +
                qgc_vr_shm::kHeaderSize +
                static_cast<uint64_t>(slotIndex) * qgc_vr_shm::kSlotBytes;
            const uint32_t stride = width * 4u;
            for (uint32_t y = 0; y < height; ++y) {
                std::memcpy(destination + static_cast<size_t>(y) * stride,
                            image.constScanLine(static_cast<int>(y)),
                            static_cast<size_t>(stride));
            }

            const uint64_t sequence = ++_sequence;
            const uint64_t timestampNs = steadyNowNs();
            slot->width = width;
            slot->height = height;
            slot->stride = stride;
            slot->pixelFormat = qgc_vr_shm::kPixelFormatRgba8888;
            slot->timestampNs = timestampNs;
            __atomic_store_n(&slot->sequence, sequence, __ATOMIC_RELEASE);
            __atomic_store_n(&_header->latestSlot, slotIndex, __ATOMIC_RELAXED);
            __atomic_store_n(&_header->frameWidth, width, __ATOMIC_RELAXED);
            __atomic_store_n(&_header->frameHeight, height, __ATOMIC_RELAXED);
            __atomic_store_n(&_header->latestTimestampNs, timestampNs,
                             __ATOMIC_RELAXED);
            __atomic_store_n(&_header->latestSequence, sequence,
                             __ATOMIC_RELEASE);
        }

        if (_owner) {
            QMetaObject::invokeMethod(
                _owner,
                [_owner = _owner, id]() {
                    if (_owner) {
                        _owner->_onWorkerFrameWritten(id);
                    }
                },
                Qt::QueuedConnection);
        }
    }

private:
    void* _mapping = nullptr;
    VRVideoBridge* _owner = nullptr;
    qgc_vr_shm::Header* _header = nullptr;
    uint64_t _sequence = 0;
    uint32_t _slotIndex = 0;
    bool _hasWritten = false;
};

VRVideoBridge::VRVideoBridge(QObject* parent)
    : QObject(parent)
{
}

VRVideoBridge::~VRVideoBridge()
{
    stop();
}

QVideoSink* VRVideoBridge::_activeSink() const
{
    QVideoSink* active = nullptr;
    for (const SinkRegistration& registration : _sinks) {
        if (!registration.owner.isNull() && !registration.sink.isNull()) {
            active = registration.sink.data();
        }
    }
    return active;
}

void VRVideoBridge::_disconnectSink()
{
    if (_frameConnection) {
        QObject::disconnect(_frameConnection);
        _frameConnection = {};
    }
    _connectedSink.clear();
}

void VRVideoBridge::_updateSinkConnection()
{
    QVideoSink* active = _publishing ? _activeSink() : nullptr;
    if (active == _connectedSink.data() && (_frameConnection || !active)) {
        return;
    }
    _disconnectSink();
    if (active) {
        _connectedSink = active;
        _frameConnection = connect(active, &QVideoSink::videoFrameChanged,
                                   this, &VRVideoBridge::_onVideoFrameChanged);
    }
}

void VRVideoBridge::setVideoSink(QObject* videoSink, QObject* owner)
{
    if (!owner) {
        return;
    }
    QVideoSink* sink = qobject_cast<QVideoSink*>(videoSink);
    if (!sink) {
        releaseVideoSink(owner);
        return;
    }
    for (SinkRegistration& registration : _sinks) {
        if (registration.owner == owner) {
            registration.sink = sink;
            _updateSinkConnection();
            return;
        }
    }
    _sinks.append({QPointer<QObject>(owner), QPointer<QVideoSink>(sink)});
    _updateSinkConnection();
}

void VRVideoBridge::releaseVideoSink(QObject* owner)
{
    if (!owner) {
        return;
    }
    bool removed = false;
    for (qsizetype i = _sinks.size() - 1; i >= 0; --i) {
        if (_sinks.at(i).owner.isNull() || _sinks.at(i).owner == owner) {
            _sinks.removeAt(i);
            removed = true;
        }
    }
    if (removed) {
        _updateSinkConnection();
    }
}

void VRVideoBridge::_onVideoFrameChanged(const QVideoFrame& frame)
{
    if (!_publishing || !frame.isValid()) {
        return;
    }
    // A mirror sink only needs the latest frame; drop frames while the
    // worker is busy instead of retaining QVideoFrames in a pending slot,
    // which can starve the camera buffer pool and freeze the Video View.
    if (_frameInFlight) {
        return;
    }
    (void) _submitFrame(frame);
}

bool VRVideoBridge::_submitFrame(const QVideoFrame& frame)
{
    if (!_publishing || !_worker || !frame.isValid()) {
        return false;
    }
    // Convert the CPU camera frame here so the QVideoFrame is released back to
    // the video source immediately; the worker only transforms and copies the
    // standalone QImage into shared memory. Never call QVideoFrame::toImage()
    // off this thread: Qt 6.11's RHI offscreen conversion can stall the video
    // pipeline and freeze the Video View.
    QImage image = QGCVideoFrameConvert::toBgr888(frame);
    if (image.isNull()) {
        image = frame.toImage();
        if (!image.isNull() && image.format() != QImage::Format_BGR888) {
            image = image.convertToFormat(QImage::Format_BGR888);
        }
    }
    if (image.isNull()) {
        return false;
    }

    _inFlightId = ++_nextFrameId;
    _frameInFlight = true;
    const int rotation = static_cast<int>(frame.rotation());
    const bool mirrored = frame.mirrored();
    VRVideoShmWorker* worker = _worker;
    QMetaObject::invokeMethod(
        worker,
        [worker, id = _inFlightId, image = std::move(image), rotation, mirrored]() mutable {
            worker->writeFrame(id, std::move(image), rotation, mirrored);
        },
        Qt::QueuedConnection);
    return true;
}

void VRVideoBridge::_onWorkerFrameWritten(quint64 id)
{
    if (id != _inFlightId) {
        return;
    }
    _frameInFlight = false;
}

void VRVideoBridge::_cleanupMapping()
{
#ifdef Q_OS_UNIX
    if (_mapping && _mappingSize > 0) {
        ::munmap(_mapping, static_cast<size_t>(_mappingSize));
    }
    if (_fd >= 0) {
        ::close(_fd);
    }
    if (!_shmPath.isEmpty()) {
        ::unlink(QFile::encodeName(_shmPath).constData());
    }
#else
    (void) _mapping;
#endif
    _mapping = nullptr;
    _mappingSize = 0;
    _fd = -1;
    _shmPath.clear();
}

bool VRVideoBridge::start(const QString& shmPath, QString* error)
{
    if (_publishing) {
        return true;
    }
#ifdef Q_OS_UNIX
    if (shmPath.isEmpty()) {
        if (error) {
            *error = tr("VR video shared-memory path is empty");
        }
        return false;
    }

    const QByteArray pathBytes = QFile::encodeName(shmPath);
    const int fd = ::open(pathBytes.constData(),
                          O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        const QString message = tr("Cannot create VR video shared memory %1: %2")
                                    .arg(shmPath, QString::fromLocal8Bit(std::strerror(errno)));
        if (error) {
            *error = message;
        }
        qCWarning(VRVideoBridgeLog) << message;
        return false;
    }

    const uint64_t totalSize =
        qgc_vr_shm::kHeaderSize +
        static_cast<uint64_t>(qgc_vr_shm::kSlotCount) * qgc_vr_shm::kSlotBytes;
    if (::ftruncate(fd, static_cast<off_t>(totalSize)) != 0) {
        const QString message = tr("Cannot size VR video shared memory %1: %2")
                                    .arg(shmPath, QString::fromLocal8Bit(std::strerror(errno)));
        ::close(fd);
        ::unlink(pathBytes.constData());
        if (error) {
            *error = message;
        }
        qCWarning(VRVideoBridgeLog) << message;
        return false;
    }

    void* mapping = ::mmap(nullptr, static_cast<size_t>(totalSize),
                           PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mapping == MAP_FAILED) {
        const QString message = tr("Cannot map VR video shared memory %1: %2")
                                    .arg(shmPath, QString::fromLocal8Bit(std::strerror(errno)));
        ::close(fd);
        ::unlink(pathBytes.constData());
        if (error) {
            *error = message;
        }
        qCWarning(VRVideoBridgeLog) << message;
        return false;
    }

    std::memset(mapping, 0, static_cast<size_t>(qgc_vr_shm::kHeaderSize));
    auto* header = static_cast<qgc_vr_shm::Header*>(mapping);
    header->magic = qgc_vr_shm::kMagic;
    header->version = qgc_vr_shm::kVersion;
    header->headerSize = qgc_vr_shm::kHeaderSize;
    header->slotCount = qgc_vr_shm::kSlotCount;
    header->slotBytes = qgc_vr_shm::kSlotBytes;
    header->pixelFormat = qgc_vr_shm::kPixelFormatRgba8888;
    header->latestSlot = UINT32_MAX;
    header->writerPid = static_cast<uint32_t>(::getpid());
    header->writerActive = 1;
    auto* overlayHeader = qgc_vr_shm::overlayAt(mapping);
    overlayHeader->magic = qgc_vr_shm::kOverlayMagic;
    overlayHeader->version = qgc_vr_shm::kOverlayVersion;
    overlayHeader->sequence = 0;
    overlayHeader->detectionCount = 0;
    auto* trigger = qgc_vr_shm::triggerAt(mapping);
    trigger->magic = qgc_vr_shm::kTriggerMagic;
    trigger->sequence = 0;
    trigger->requestId = 0;
    __atomic_thread_fence(__ATOMIC_RELEASE);

    _fd = fd;
    _mapping = mapping;
    _mappingSize = totalSize;
    _shmPath = shmPath;
    _frameInFlight = false;
    _nextFrameId = 0;
    _inFlightId = 0;
    _overlaySequence = 0;
    _lastSelectionRequestId = 0;
    _lastRotation.store(0, std::memory_order_release);
    _lastMirrored.store(false, std::memory_order_release);

    _thread = new QThread(this);
    _worker = new VRVideoShmWorker(_mapping, this);
    _worker->moveToThread(_thread);
    connect(_thread, &QThread::finished, _worker, &QObject::deleteLater);
    _thread->start();

    _publishing = true;
    _updateSinkConnection();
    qCInfo(VRVideoBridgeLog) << "Publishing QGC video frames to" << shmPath;
    return true;
#else
    Q_UNUSED(shmPath);
    if (error) {
        *error = tr("VR video shared memory is only supported on Unix");
    }
    return false;
#endif
}

void VRVideoBridge::publishVisionOverlay(const VisionOverlay& overlay)
{
    if (!_publishing || !_mapping) {
        return;
    }
    auto* header = qgc_vr_shm::overlayAt(_mapping);
    ++_overlaySequence;
    __atomic_store_n(&header->sequence, _overlaySequence, __ATOMIC_RELEASE);

    header->magic = qgc_vr_shm::kOverlayMagic;
    header->version = qgc_vr_shm::kOverlayVersion;
    header->frameSequence = overlay.frameSequence;
    header->imageWidth = static_cast<uint32_t>(std::max(0, overlay.imageWidth));
    header->imageHeight = static_cast<uint32_t>(std::max(0, overlay.imageHeight));
    uint32_t flags = 0;
    if (overlay.running) {
        flags |= qgc_vr_shm::kOverlayFlagRunning;
    }
    if (overlay.tracking) {
        flags |= qgc_vr_shm::kOverlayFlagTracking;
    }
    if (overlay.trackingLost) {
        flags |= qgc_vr_shm::kOverlayFlagTrackingLost;
    }
    if (overlay.caught) {
        flags |= qgc_vr_shm::kOverlayFlagCaught;
    }
    header->flags = flags;

    const int rotation = _lastRotation.load(std::memory_order_acquire);
    const bool mirrored = _lastMirrored.load(std::memory_order_acquire);
    const auto toWireBox = [rotation, mirrored](const OverlayBox& source) {
        const OverlayBox transformed =
            transformOverlayBox(source, rotation, mirrored);
        qgc_vr_shm::Box box{};
        box.x = transformed.x;
        box.y = transformed.y;
        box.width = transformed.width;
        box.height = transformed.height;
        box.confidence = transformed.confidence;
        box.classId = transformed.classId;
        return box;
    };

    const uint32_t count = static_cast<uint32_t>(
        std::min<qsizetype>(overlay.detections.size(),
                            qgc_vr_shm::kMaxDetections));
    header->detectionCount = count;
    for (uint32_t i = 0; i < count; ++i) {
        header->detections[i] = toWireBox(overlay.detections.at(i));
    }
    if (overlay.hasTrackedBox) {
        header->trackedBox = toWireBox(overlay.trackedBox);
    } else {
        header->trackedBox = {};
    }

    ++_overlaySequence;
    __atomic_store_n(&header->sequence, _overlaySequence, __ATOMIC_RELEASE);
}

bool VRVideoBridge::takeSelectionRequest(SelectionRequest* request)
{
    if (!request || !_mapping) {
        return false;
    }
    const auto* trigger = qgc_vr_shm::triggerAt(_mapping);
    for (int attempt = 0; attempt < 8; ++attempt) {
        const uint64_t seq1 =
            __atomic_load_n(&trigger->sequence, __ATOMIC_ACQUIRE);
        if (seq1 & 1u) {
            continue;
        }
        const uint32_t magic = trigger->magic;
        const quint64 requestId = trigger->requestId;
        const quint64 frameSequence = trigger->frameSequence;
        const qgc_vr_shm::Box box = trigger->box;
        const uint64_t seq2 =
            __atomic_load_n(&trigger->sequence, __ATOMIC_ACQUIRE);
        if (seq1 != seq2 || (seq2 & 1u)) {
            continue;
        }
        if (magic != qgc_vr_shm::kTriggerMagic ||
            requestId == 0 || requestId <= _lastSelectionRequestId ||
            !(box.width > 0.0f) || !(box.height > 0.0f)) {
            return false;
        }
        const int rotation = _lastRotation.load(std::memory_order_acquire);
        const bool mirrored = _lastMirrored.load(std::memory_order_acquire);
        VRVideoBridge::OverlayBox sourceBox;
        sourceBox.x = box.x;
        sourceBox.y = box.y;
        sourceBox.width = box.width;
        sourceBox.height = box.height;
        sourceBox.confidence = box.confidence;
        sourceBox.classId = box.classId;
        sourceBox = inverseTransformOverlayBox(sourceBox, rotation, mirrored);

        _lastSelectionRequestId = requestId;
        request->requestId = requestId;
        request->frameSequence = frameSequence;
        request->x = sourceBox.x;
        request->y = sourceBox.y;
        request->width = sourceBox.width;
        request->height = sourceBox.height;
        return true;
    }
    return false;
}

void VRVideoBridge::stop()
{
    if (!_publishing && !_thread && !_mapping) {
        return;
    }
    if (_publishing && _mapping) {
        VisionOverlay cleared;
        publishVisionOverlay(cleared);
    }
    _publishing = false;
    _disconnectSink();
    _frameInFlight = false;

    if (_thread) {
        if (_worker) {
            QMetaObject::invokeMethod(_worker, []() {}, Qt::BlockingQueuedConnection);
        }
        _thread->quit();
        _thread->wait();
        _worker = nullptr;
        delete _thread;
        _thread = nullptr;
    }
    if (_mapping) {
        qCInfo(VRVideoBridgeLog) << "Stopped QGC video shared memory" << _shmPath;
    }
    _cleanupMapping();
}
