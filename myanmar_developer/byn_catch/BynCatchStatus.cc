#include "BynCatchStatus.h"
#include "BynDroneDetector.h"

#include <QtCore/QGlobalStatic>
#include <QtQml/QJSEngine>

Q_GLOBAL_STATIC(BynCatchStatus, s_bynCatchStatus)

BynCatchStatus::BynCatchStatus(QObject* parent)
    : QObject(parent)
    , _detector(new BynDroneDetector(this))
{
    connect(_detector, &BynDroneDetector::detectionsChanged,
            this, &BynCatchStatus::detectionsChanged);
    connect(_detector, &BynDroneDetector::frameSequenceChanged,
            this, &BynCatchStatus::frameSequenceChanged);
    connect(_detector, &BynDroneDetector::frameSizeChanged,
            this, &BynCatchStatus::frameSizeChanged);
    connect(_detector, &BynDroneDetector::trackingChanged,
            this, &BynCatchStatus::_onDetectorTrackingChanged);
    connect(_detector, &BynDroneDetector::trackedBoxChanged,
            this, &BynCatchStatus::trackedBoxChanged);
    connect(_detector, &BynDroneDetector::trackingLostChanged,
            this, &BynCatchStatus::trackingLostChanged);
    connect(_detector, &BynDroneDetector::trackingStarted,
            this, &BynCatchStatus::trackingStarted);
    connect(_detector, &BynDroneDetector::trackingUpdated,
            this, &BynCatchStatus::_onDetectorTrackingUpdated);
    connect(_detector, &BynDroneDetector::trackingInitFailed,
            this, &BynCatchStatus::_onDetectorTrackingInitFailed);
}

BynCatchStatus* BynCatchStatus::instance()
{
    return s_bynCatchStatus();
}

BynCatchStatus* BynCatchStatus::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/)
{
    BynCatchStatus* status = instance();
    QJSEngine::setObjectOwnership(status, QJSEngine::CppOwnership);
    return status;
}

void BynCatchStatus::setRunning(bool running)
{
    if (_running == running) {
        return;
    }

    _running = running;
    if (_running) {
        _detector->setActive(true);
    } else {
        _detector->stopTracking();
        _detector->setActive(false);
    }

    emit runningChanged();
}

QVariantList BynCatchStatus::detections() const
{
    return _detector ? _detector->detections() : QVariantList();
}

quint64 BynCatchStatus::frameSequence() const
{
    return _detector ? _detector->frameSequence() : 0;
}

int BynCatchStatus::frameWidth() const
{
    return _detector ? _detector->frameWidth() : 0;
}

int BynCatchStatus::frameHeight() const
{
    return _detector ? _detector->frameHeight() : 0;
}

bool BynCatchStatus::tracking() const
{
    return _tracking;
}

QVariantMap BynCatchStatus::trackedBox() const
{
    return _detector ? _detector->trackedBox() : QVariantMap();
}

bool BynCatchStatus::trackingLost() const
{
    return _detector ? _detector->trackingLost() : false;
}

void BynCatchStatus::setVideoSink(QObject* videoSink, QObject* owner)
{
    if (videoSink == nullptr) {
        if (owner && _videoSinkOwner && _videoSinkOwner != owner) {
            return;
        }
        _videoSinkOwner = nullptr;
        if (_detector) {
            _detector->setVideoSink(nullptr);
        }
        return;
    }

    _videoSinkOwner = owner;
    if (_detector) {
        _detector->setVideoSink(videoSink);
    }
}

bool BynCatchStatus::beginTracking(
    qint64 sequence, double x, double y, double width, double height)
{
    if (!_running || !_detector || sequence < 0 ||
        !(width > 0.0) || !(height > 0.0)) {
        return false;
    }
    _detector->startTracking(static_cast<quint64>(sequence), x, y, width, height);
    return true;
}

void BynCatchStatus::cancelTracking()
{
    if (_detector) {
        _detector->stopTracking();
    }
}

void BynCatchStatus::_onDetectorTrackingChanged()
{
    const bool tracking = _detector && _detector->tracking();
    if (_tracking == tracking) {
        return;
    }
    _tracking = tracking;
    emit trackingChanged();
    if (!_tracking) {
        emit trackingStopped();
    }
}

void BynCatchStatus::_onDetectorTrackingUpdated(
    quint64 sequence, const QVariantMap& box, bool lost, qint64 stampNs)
{
    emit trackingObservation(sequence, box, lost, stampNs);
}

void BynCatchStatus::_onDetectorTrackingInitFailed(const QString& reason)
{
    emit trackingInitFailed(reason);
}
