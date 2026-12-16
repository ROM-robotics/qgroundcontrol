#include "BynCatchController.h"

#include <QtCore/QMetaObject>
#include <QtCore/QDebug>
#include <QtCore/QtMath>
#include <QtMath>
#include <QtQml/QQmlProperty>

namespace {
constexpr int kMavCmdDoOrbit = 34;          // MAV_CMD_DO_ORBIT
constexpr int kMavResultAccepted = 0;       // MAV_RESULT_ACCEPTED
constexpr int kFailsafeTimeoutMs = 10 * 60 * 1000;
}

BynCatchController::BynCatchController(QObject* parent)
    : QObject(parent)
{
    _failsafeTimer.setSingleShot(true);
    _failsafeTimer.setInterval(kFailsafeTimeoutMs);
    connect(&_failsafeTimer, &QTimer::timeout, this, &BynCatchController::_onFailsafeTimeout);
}

void BynCatchController::setActiveVehicle(QObject* vehicle)
{
    if (_activeVehicle == vehicle) {
        return;
    }

    if (_activeVehicle) {
        disconnect(_activeVehicle, nullptr, this, nullptr);
    }

    _activeVehicle = vehicle;

    if (_activeVehicle) {
        connect(_activeVehicle, SIGNAL(coordinateChanged(QGeoCoordinate)), this, SLOT(_onVehicleCoordinateChanged()));
        connect(_activeVehicle, SIGNAL(mavCommandResult(int,int,int,int,int)), this, SLOT(_onVehicleMavCommandResult(int,int,int,int,int)));
        connect(_activeVehicle, SIGNAL(flyingChanged(bool)), this, SLOT(_onVehicleFlyingChanged()));
        connect(_activeVehicle, SIGNAL(flightModeChanged(QString)), this, SLOT(_onVehicleFlightModeChanged()));
    }

    if (_running) {
        _setStatus(tr("BYN Catch: active vehicle changed, cancelling"));
        _cleanup(true);
    } else {
        _resetProgress();
        _centerCoord = QGeoCoordinate();
    }

    emit activeVehicleChanged();
}

void BynCatchController::setRadiusM(double radiusM)
{
    if (qFuzzyCompare(_radiusM, radiusM)) {
        return;
    }
    _radiusM = radiusM;
    emit radiusMChanged();
}

void BynCatchController::setTurns(int turns)
{
    if (_turns == turns) {
        return;
    }
    _turns = turns;
    emit turnsChanged();
}

void BynCatchController::setSpeedMps(double speedMps)
{
    if (qFuzzyCompare(_speedMps, speedMps)) {
        return;
    }
    _speedMps = speedMps;
    emit speedMpsChanged();
}

bool BynCatchController::canActivate() const
{
    if (_running || !_activeVehicle || !_vehicleFlying()) {
        return false;
    }

    const QString fm = _vehicleFlightMode().toLower();
    return (fm == QStringLiteral("hold") || fm == QStringLiteral("loiter"));
}

bool BynCatchController::start()
{
    if (!canActivate()) {
        return false;
    }

    const QGeoCoordinate center = _vehicleCoordinate();
    if (!center.isValid()) {
        _setStatus(tr("BYN Catch: invalid vehicle position"));
        return false;
    }

    const double amslAlt = _vehicleAltitudeAmsl();
    if (qIsNaN(amslAlt)) {
        _setStatus(tr("BYN Catch: invalid altitude"));
        return false;
    }

    _resetProgress();
    _centerCoord = center;
    _running = true;
    emit runningChanged();

    _setStatus(tr("BYN Catch: starting orbit (%1 turns, %2 m radius)").arg(_turns).arg(_radiusM, 0, 'f', 1));

    // PX4 v1.17 DO_ORBIT does not auto-complete after N turns (param4 unused by orbit task).
    // We command orbit and track completed revolutions locally, then command RTL.
    if (!_callVehicleGuidedOrbit(_centerCoord, _radiusM, amslAlt, _turns, _speedMps)) {
        _setStatus(tr("BYN Catch: failed to start orbit command"));
        _cleanup(true);
        return false;
    }
    _failsafeTimer.start();

    return true;
}

void BynCatchController::cancel()
{
    if (!_running) {
        return;
    }
    _setStatus(tr("BYN Catch: cancelled"));
    _cleanup(true);
}

void BynCatchController::_resetProgress()
{
    _lastBearingDeg = qQNaN();
    _accumulatedDeg = 0.0;
    _tracking = false;
    _rtlSent = false;

    if (!qFuzzyIsNull(_turnsCompleted)) {
        _turnsCompleted = 0.0;
        emit turnsCompletedChanged();
    } else {
        _turnsCompleted = 0.0;
    }
}

void BynCatchController::_cleanup(bool stopFailsafe)
{
    if (stopFailsafe) {
        _failsafeTimer.stop();
    }
    _tracking = false;

    if (_running) {
        _running = false;
        emit runningChanged();
    }
}

void BynCatchController::_setStatus(const QString& text)
{
    if (_statusText == text) {
        return;
    }
    _statusText = text;
    qDebug() << text;
    emit statusTextChanged();
}

double BynCatchController::_normalizeDeltaDeg(double delta)
{
    while (delta > 180.0) {
        delta -= 360.0;
    }
    while (delta < -180.0) {
        delta += 360.0;
    }
    return delta;
}

void BynCatchController::_finishAndRtl(const QString& reason)
{
    if (!_running || _rtlSent) {
        return;
    }

    _rtlSent = true;
    _setStatus(reason);

    _callVehicleGuidedRtl();
    _cleanup(true);
}

void BynCatchController::_handleProgress(const QGeoCoordinate& coord)
{
    if (!_running || _rtlSent || !_activeVehicle || !coord.isValid() || !_centerCoord.isValid()) {
        return;
    }

    if (!_vehicleFlying()) {
        _setStatus(tr("BYN Catch: vehicle not flying, stopping"));
        _cleanup(true);
        return;
    }

    const double distanceM = _centerCoord.distanceTo(coord);

    // Wait until the vehicle has moved near the orbit radius before counting turns.
    // This avoids counting the initial center->orbit transition.
    if (!_tracking) {
        if (distanceM >= qMax(_radiusM * 0.5, 0.5)) {
            _tracking = true;
            _lastBearingDeg = _centerCoord.azimuthTo(coord);
            _setStatus(tr("BYN Catch: tracking turns (%1/%2)").arg(QString::number(_turnsCompleted, 'f', 2)).arg(_turns));
        }
        return;
    }

    const double bearing = _centerCoord.azimuthTo(coord);
    if (qIsNaN(bearing)) {
        return;
    }

    const double delta = _normalizeDeltaDeg(bearing - _lastBearingDeg);
    _lastBearingDeg = bearing;

    const double absDelta = qAbs(delta);
    // Ignore tiny/noisy updates and unrealistic spikes.
    // Also ignore updates when position estimate is too close to center (poor bearing geometry).
    if (absDelta < 0.05 || absDelta > 120.0) {
        return;
    }
    if (distanceM < 0.5) {
        return;
    }

    _accumulatedDeg += absDelta;
    _turnsCompleted = _accumulatedDeg / 360.0;
    emit turnsCompletedChanged();

    if (_accumulatedDeg >= (_turns * 360.0)) {
        _finishAndRtl(tr("BYN Catch: %1 turns complete, returning home").arg(_turns));
    }
}

QGeoCoordinate BynCatchController::_vehicleCoordinate() const
{
    if (!_activeVehicle) {
        return QGeoCoordinate();
    }
    return _activeVehicle->property("coordinate").value<QGeoCoordinate>();
}

bool BynCatchController::_vehicleFlying() const
{
    return _activeVehicle && _activeVehicle->property("flying").toBool();
}

QString BynCatchController::_vehicleFlightMode() const
{
    return _activeVehicle ? _activeVehicle->property("flightMode").toString() : QString();
}

double BynCatchController::_vehicleAltitudeAmsl() const
{
    if (!_activeVehicle) {
        return qQNaN();
    }

    QObject* vehicleFactGroup = qvariant_cast<QObject*>(_activeVehicle->property("vehicle"));
    if (vehicleFactGroup) {
        QObject* amslFact = qvariant_cast<QObject*>(vehicleFactGroup->property("altitudeAMSL"));
        if (amslFact) {
            bool ok = false;
            const double amsl = amslFact->property("rawValue").toDouble(&ok);
            if (ok && !qIsNaN(amsl)) {
                return amsl;
            }
        }

        QObject* relAltFact = qvariant_cast<QObject*>(vehicleFactGroup->property("altitudeRelative"));
        const QGeoCoordinate home = _vehicleHomePosition();
        if (relAltFact && home.isValid() && !qIsNaN(home.altitude())) {
            bool ok = false;
            const double relAlt = relAltFact->property("rawValue").toDouble(&ok);
            if (ok && !qIsNaN(relAlt)) {
                return relAlt + home.altitude();
            }
        }
    }

    const QGeoCoordinate coord = _vehicleCoordinate();
    return (!qIsNaN(coord.altitude()) ? coord.altitude() : qQNaN());
}

QGeoCoordinate BynCatchController::_vehicleHomePosition() const
{
    if (!_activeVehicle) {
        return QGeoCoordinate();
    }
    return _activeVehicle->property("homePosition").value<QGeoCoordinate>();
}

bool BynCatchController::_callVehicleGuidedOrbit(const QGeoCoordinate& center, double radius, double amslAlt, double turns, double velocityMps)
{
    if (!_activeVehicle) {
        return false;
    }

    return QMetaObject::invokeMethod(
        _activeVehicle,
        "guidedModeOrbit",
        Q_ARG(QGeoCoordinate, center),
        Q_ARG(double, radius),
        Q_ARG(double, amslAlt),
        Q_ARG(double, turns),
        Q_ARG(double, velocityMps));
}

bool BynCatchController::_callVehicleGuidedRtl()
{
    if (!_activeVehicle) {
        return false;
    }
    return QMetaObject::invokeMethod(_activeVehicle, "guidedModeRTL", Q_ARG(bool, false));
}

void BynCatchController::_onVehicleCoordinateChanged()
{
    _handleProgress(_vehicleCoordinate());
}

void BynCatchController::_onVehicleMavCommandResult(int /*vehicleId*/, int /*component*/, int command, int result, int /*failureCode*/)
{
    if (!_running || _rtlSent) {
        return;
    }

    if (command != kMavCmdDoOrbit) {
        return;
    }

    if (result != kMavResultAccepted) {
        _setStatus(tr("BYN Catch: orbit command rejected (%1), cancelling").arg(result));
        _cleanup(true);
    }
}

void BynCatchController::_onVehicleFlyingChanged()
{
    if (_running && _activeVehicle && !_vehicleFlying()) {
        _setStatus(tr("BYN Catch: vehicle stopped flying, cancelling"));
        _cleanup(true);
    }
}

void BynCatchController::_onVehicleFlightModeChanged()
{
    if (!_running || _rtlSent || !_activeVehicle) {
        return;
    }

    const QString fm = _vehicleFlightMode().toLower();
    // PX4 usually switches to Orbit during execution; allow Hold/Loiter/Orbit.
    if (fm != QStringLiteral("orbit") && fm != QStringLiteral("hold") && fm != QStringLiteral("loiter")) {
        _setStatus(tr("BYN Catch: flight mode changed (%1), cancelling").arg(_vehicleFlightMode()));
        _cleanup(true);
    }
}

void BynCatchController::_onFailsafeTimeout()
{
    if (_running && !_rtlSent) {
        _finishAndRtl(tr("BYN Catch: failsafe timeout reached, returning home"));
    }
}
