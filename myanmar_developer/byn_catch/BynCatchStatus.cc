#include "BynCatchStatus.h"
#include "BynDroneDetector.h"

#include "byn_drone_detector/debug_log.hpp"

#include <QtQml/QJSEngine>

BynCatchStatus::BynCatchStatus(QObject* parent)
    : QObject(parent)
    , _detector(new BynDroneDetector(this))
{
    BYN_DEBUG_CATCH("singleton created");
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
    static BynCatchStatus* status = new BynCatchStatus();
    return status;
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
    BYN_DEBUG_CATCH("status running=" << running);
    if (_running) {
        _detector->setActive(true);
    } else {
        _detector->stopTracking();
        _detector->setActive(false);
    }

    emit runningChanged();
}

void BynCatchStatus::setCaught(bool caught)
{
    if (_caught == caught) {
        return;
    }

    _caught = caught;
    BYN_DEBUG_CATCH("status caught=" << caught);
    emit caughtChanged();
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
    QObject* const previousSink = _detector ? _detector->videoSink() : nullptr;
    QObject* const previousOwner = _videoSinkOwner.data();

    if (videoSink == nullptr) {
        if (owner && _videoSinkOwner && _videoSinkOwner != owner) {
            return;
        }
        _videoSinkOwner = nullptr;
        if (_detector) {
            _detector->setVideoSink(nullptr);
        }
        if (previousSink || previousOwner) {
            BYN_DEBUG_VIDEO("clear sink previous=" << (const void*)previousSink
                << " owner=" << (const void*)owner << " running=" << _running);
        }
        return;
    }

    if (previousSink == videoSink) {
        return;
    }
    _videoSinkOwner = owner;
    if (_detector) {
        _detector->setVideoSink(videoSink);
    }
    BYN_DEBUG_VIDEO("bind sink=" << (const void*)videoSink
        << " owner=" << (const void*)owner << " running=" << _running);
}

bool BynCatchStatus::beginTracking(
    qint64 sequence, double x, double y, double width, double height)
{
    if (!_running || !_detector || sequence < 0 ||
        !(width > 0.0) || !(height > 0.0)) {
        BYN_DEBUG_CATCH("beginTracking rejected seq=" << sequence
            << " box=(" << x << "," << y << "," << width << "," << height << ")"
            << " running=" << _running);
        return false;
    }
    BYN_DEBUG_CATCH("beginTracking seq=" << sequence
        << " box=(" << x << "," << y << "," << width << "," << height << ")");
    _detector->startTracking(static_cast<quint64>(sequence), x, y, width, height);
    return true;
}

void BynCatchStatus::cancelTracking()
{
    BYN_DEBUG_CATCH("cancelTracking");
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
    BYN_DEBUG_LIGHT_TRACKER("tracking=" << tracking);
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
