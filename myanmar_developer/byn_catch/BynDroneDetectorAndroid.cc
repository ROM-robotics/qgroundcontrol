#include "BynDroneDetector.h"

#include <QtCore/QDebug>

// Android builds do not bundle the desktop x86_64 OpenCV/ONNX Runtime/rom SDK
// runtime used by byn_drone_detector. Keep the QML-facing surface available
// while reporting that no detections or tracking are produced.
namespace byn_drone_detector {
class DroneDetector {};
class LightTracker {};
}

BynDroneDetectorWorker::BynDroneDetectorWorker(QObject* parent)
    : QObject(parent)
{
}

BynDroneDetectorWorker::~BynDroneDetectorWorker() = default;

void BynDroneDetectorWorker::processFrame(quint64 sequence, const QImage& image)
{
    Q_UNUSED(sequence);
    Q_UNUSED(image);
}

void BynDroneDetectorWorker::startTracking(
    quint64 sequence, double x, double y, double width, double height)
{
    Q_UNUSED(sequence);
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(width);
    Q_UNUSED(height);
}

void BynDroneDetectorWorker::stopTracking()
{
}

bool BynDroneDetectorWorker::_ensureDetector()
{
    return false;
}

bool BynDroneDetectorWorker::_ensureTracker()
{
    return false;
}

QVariantMap BynDroneDetectorWorker::_trackedBoxMap(
    const QImage& image, int x, int y, int width, int height,
    float confidence, bool lost) const
{
    Q_UNUSED(image);
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(width);
    Q_UNUSED(height);
    Q_UNUSED(confidence);
    Q_UNUSED(lost);
    return {};
}

void BynDroneDetectorWorker::_rememberFrame(quint64 sequence, const QImage& image)
{
    Q_UNUSED(sequence);
    Q_UNUSED(image);
}

QImage BynDroneDetectorWorker::_frameForSequence(quint64 sequence) const
{
    Q_UNUSED(sequence);
    return {};
}

BynDroneDetector::BynDroneDetector(QObject* parent)
    : QObject(parent)
{
    qWarning() << "BynDroneDetector: drone detection/tracking is unavailable on Android";
}

BynDroneDetector::~BynDroneDetector() = default;

void BynDroneDetector::setActive(bool active)
{
    if (_active == active) {
        return;
    }

    _active = active;
    if (!_active) {
        _clearTrackingState();
        if (!_detections.isEmpty()) {
            _detections.clear();
            emit detectionsChanged();
        }
    }

    emit activeChanged();
}

void BynDroneDetector::setVideoSink(QObject* videoSinkObject)
{
    QVideoSink* videoSink = qobject_cast<QVideoSink*>(videoSinkObject);
    if (_videoSink == videoSink) {
        return;
    }

    _videoSink = videoSink;
    if (!_detections.isEmpty()) {
        _detections.clear();
        emit detectionsChanged();
    }
    emit videoSinkChanged();
}

void BynDroneDetector::startTracking(
    quint64 sequence, double x, double y, double width, double height)
{
    Q_UNUSED(sequence);
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(width);
    Q_UNUSED(height);

    if (!_active) {
        emit trackingInitFailed(QStringLiteral("Detector is not active"));
        return;
    }
    emit trackingInitFailed(QStringLiteral("Drone detector is not available on Android"));
}

void BynDroneDetector::stopTracking()
{
    _clearTrackingState();
}

void BynDroneDetector::_ensureWorker()
{
}

void BynDroneDetector::_clearTrackingState()
{
    const bool hadTracking = _tracking;
    const bool hadLost = _trackingLost;
    const bool hadBox = !_trackedBox.isEmpty();

    _tracking = false;
    _trackingLost = false;
    _trackedBox.clear();

    if (hadTracking) {
        emit trackingChanged();
    }
    if (hadLost) {
        emit trackingLostChanged();
    }
    if (hadBox) {
        emit trackedBoxChanged();
    }
}

void BynDroneDetector::_onVideoFrameChanged(const QVideoFrame& frame)
{
    Q_UNUSED(frame);
}

void BynDroneDetector::_onDetectionsReady(quint64 sequence, const QVariantList& detections)
{
    Q_UNUSED(sequence);
    Q_UNUSED(detections);
}

void BynDroneDetector::_onFrameDone(quint64 sequence)
{
    Q_UNUSED(sequence);
}

void BynDroneDetector::_onTrackingStarted(quint64 sequence)
{
    Q_UNUSED(sequence);
}

void BynDroneDetector::_onTrackingInitFailed(const QString& reason)
{
    Q_UNUSED(reason);
}

void BynDroneDetector::_onTrackingUpdated(
    quint64 sequence, const QVariantMap& box, bool lost, qint64 stampNs)
{
    Q_UNUSED(sequence);
    Q_UNUSED(box);
    Q_UNUSED(lost);
    Q_UNUSED(stampNs);
}
