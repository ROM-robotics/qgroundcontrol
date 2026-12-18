#include "BynCatchController.h"
#include "BynCatchStatus.h"
#include "BynVehicleAdapter.h"
#include "byn/vision_png_follower.hpp"

#include "Vehicle.h"

#include <QtCore/QMetaObject>
#include <QtCore/QDebug>
#include <QtCore/QtMath>
#include <QtMath>
#include <QtQml/QQmlProperty>

#include <algorithm>
#include <cmath>
#include <exception>

namespace {

constexpr int kMavCmdDoOrbit = 34;          // MAV_CMD_DO_ORBIT
constexpr int kMavCmdDoSetMode = 176;       // MAV_CMD_DO_SET_MODE
constexpr int kMavResultAccepted = 0;       // MAV_RESULT_ACCEPTED

constexpr auto kWarmupDuration = std::chrono::milliseconds(200);
constexpr auto kOffboardTimeout = std::chrono::milliseconds(2000);
constexpr auto kStopRetryInterval = std::chrono::milliseconds(500);
constexpr auto kStopFallbackGrace = std::chrono::milliseconds(300);
constexpr double kBlendDurationSeconds = 0.4;

byn::VisionPngConfig buildVisionPngConfig()
{
    byn::VisionPngConfig config;
    config.focal_length = 240.0;
    config.image_width = 640;
    config.image_height = 480;
    config.principal_point_x = 320.0;
    config.principal_point_y = 240.0;

    if (BynCatchStatus* status = BynCatchStatus::instance()) {
        const int frameWidth = status->frameWidth();
        const int frameHeight = status->frameHeight();
        if (frameWidth > 0 && frameHeight > 0) {
            config.image_width = frameWidth;
            config.image_height = frameHeight;
            config.principal_point_x = static_cast<double>(frameWidth) / 2.0;
            config.principal_point_y = static_cast<double>(frameHeight) / 2.0;
            // Upward video has a 90 degree vertical FOV.
            config.focal_length = static_cast<double>(frameHeight) / 2.0;
        }
    }

    // CV camera -> PX4 FRD body for the upward camera (quat "0 1 0 0").
    config.camera_to_body << 1.0, 0.0, 0.0,
                             0.0, -1.0, 0.0,
                             0.0, 0.0, -1.0;

    config.N_png = 4.0;
    config.horizontal_speed = 6.0;
    config.position_mode_horizontal_speed = 5.0;
    config.d_gain = 1.0;
    config.z_vel_max_speed_up = 2.0;
    config.z_vel_max_speed_down = 1.5;
    config.mpc_yawrate_auto_max = 60.0;
    config.mpc_man_y_max = 150.0;
    config.kv = 2.0;
    config.kz = 2.0;
    config.control_wz_gain_1_p = 0.0040;
    config.control_wz_gain_2_i = 0.0005;
    config.control_wz_gain_3_d = 0.0;
    config.control_vz_gain_1_p = 0.0650;
    config.control_vz_gain_2_i = 0.0005;
    config.control_vz_gain_3_d = 0.0;
    config.p_gain_vx = 0.0400;
    config.i_gain_vx = 0.0001;
    config.d_gain_vx = 0.9000;
    config.k_ey = 0.012;
    config.rom_vz_complementary_pid_ratio = 0.3;
    config.coast_thresh = 30;
    config.lost_thresh = 90;
    config.coast_thresh_timeout_seconds = 0.10;
    config.lost_thresh_timeout_seconds = 1.0;
    config.detection_timeout_seconds = 0.20;
    config.re_search_yaw_rate_after_track_lost_rd_per_sec = 0.20;
    config.return_home_timeout_seconds = 120.0;
    config.approach_enabled = false;
    config.approach_bbox_width = 120.0;
    config.approach_resume_bbox_width = 110.0;
    config.approach_resume_confirm_seconds = 0.5;
    config.approach_kp = 1.0;
    config.approach_max_speed = 1.5;
    config.approach_accel_limit = 0.5;
    config.hybrid_blend_start_width = 40.0;
    config.nn_residual_gain = 1.0;
    config.yaw_rate_limit = 1.8;
    config.stop_width_ratio = 0.25;
    return config;
}

} // namespace

BynCatchController::BynCatchController(QObject* parent)
    : QObject(parent)
{
    _failsafeTimer.setSingleShot(true);
    _failsafeTimer.setInterval(_failsafeTimeoutMin * 60 * 1000);
    connect(&_failsafeTimer, &QTimer::timeout, this, &BynCatchController::_onFailsafeTimeout);

    _controlTimer.setInterval(5);
    _controlTimer.setTimerType(Qt::PreciseTimer);
    connect(&_controlTimer, &QTimer::timeout, this, &BynCatchController::_onControlTick);

    _guidanceTimer.setInterval(25);
    _guidanceTimer.setTimerType(Qt::PreciseTimer);
    connect(&_guidanceTimer, &QTimer::timeout, this, &BynCatchController::_onGuidanceTick);

    _streamTimer.setInterval(40);
    _streamTimer.setTimerType(Qt::PreciseTimer);
    connect(&_streamTimer, &QTimer::timeout, this, &BynCatchController::_onStreamTick);

    BynCatchStatus* status = BynCatchStatus::instance();
    connect(status, &BynCatchStatus::trackingChanged,
            this, &BynCatchController::_onStatusTrackingChanged);
    connect(status, &BynCatchStatus::trackingObservation,
            this, &BynCatchController::_onStatusTrackingObservation);
    connect(status, &BynCatchStatus::trackingInitFailed,
            this, &BynCatchController::_onStatusTrackingInitFailed);
}

BynCatchController::~BynCatchController()
{
    if (_running) {
        _cleanup(true);
    } else {
        _clearCatchObjects();
    }
}

void BynCatchController::setActiveVehicle(QObject* vehicle)
{
    if (_activeVehicle == vehicle) {
        return;
    }

    if (_running) {
        Vehicle* oldVehicle = _vehicle();
        if (oldVehicle && _streamingActive) {
            oldVehicle->sendGuidedVelocityYawRate(0.0, 0.0, 0.0, 0.0);
            oldVehicle->leaveGuidedVelocityControl();
        }
    }

    if (_activeVehicle) {
        disconnect(_activeVehicle, nullptr, this, nullptr);
    }

    _activeVehicle = vehicle;

    if (_activeVehicle) {
        connect(_activeVehicle, SIGNAL(coordinateChanged(QGeoCoordinate)), this, SLOT(_onVehicleCoordinateChanged()));
        connect(_activeVehicle, SIGNAL(mavCommandResult(int,int,int,int,int)), this, SLOT(_onVehicleMavCommandResult(int,int,int,int,int)));
        connect(_activeVehicle, SIGNAL(flyingChanged(bool)), this, SLOT(_onVehicleFlyingChanged()));
        connect(_activeVehicle, SIGNAL(flightModeChanged(QString)), this, SLOT(_onVehicleFlightModeChanged(QString)));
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

void BynCatchController::setFailsafeTimeoutMin(int minutes)
{
    if (minutes < 1 || minutes == _failsafeTimeoutMin) {
        return;
    }
    _failsafeTimeoutMin = minutes;
    _failsafeTimer.setInterval(_failsafeTimeoutMin * 60 * 1000);
    emit failsafeTimeoutMinChanged();
}

void BynCatchController::setPositionSearch(bool positionSearch)
{
    if (_running || _positionSearch == positionSearch) {
        return;
    }
    _positionSearch = positionSearch;
    emit positionSearchChanged();
}

QString BynCatchController::stateName() const
{
    switch (_state) {
    case State::Idle: return QStringLiteral("IDLE");
    case State::OrbitSearch: return QStringLiteral("ORBIT_SEARCH");
    case State::PositionSearch: return QStringLiteral("POSITION_SEARCH");
    case State::CatchHandoff: return QStringLiteral("CATCH_HANDOFF");
    case State::CatchTracking: return QStringLiteral("CATCH_TRACKING");
    case State::Coast: return QStringLiteral("COAST");
    case State::HoverLost: return QStringLiteral("HOVER_LOST");
    case State::Stop: return QStringLiteral("STOP");
    }
    return QStringLiteral("UNKNOWN");
}

bool BynCatchController::canActivate() const
{
    return !_running && _activeVehicle && _vehicleFlying() && _vehicleSupportsGuidedVelocityControl();
}

bool BynCatchController::start()
{
    if (!canActivate()) {
        return false;
    }

    QGeoCoordinate center;
    double amslAlt = 0.0;
    if (!_positionSearch) {
        center = _vehicleCoordinate();
        if (!center.isValid()) {
            _setStatus(tr("BYN Catch: invalid vehicle position"));
            return false;
        }

        amslAlt = _vehicleAltitudeAmsl();
        if (qIsNaN(amslAlt)) {
            _setStatus(tr("BYN Catch: invalid altitude"));
            return false;
        }
    }

    _resetProgress();
    _clearCatchObjects();
    _clearMailbox();
    _centerCoord = center;
    _running = true;
    _streamingActive = false;
    _hasValidObservation = false;
    _latestObservationLost = false;
    _offboardRequested = false;
    _offboardConfirmed = false;
    _stopKind = StopKind::None;
    _setState(_positionSearch ? State::PositionSearch : State::OrbitSearch);
    emit runningChanged();
    BynCatchStatus::instance()->setRunning(true);

    if (_positionSearch) {
        _setStatus(tr("BYN Catch: position search — fly manually and click a detected target"));
        _failsafeTimer.start();
        return true;
    }

    _setStatus(tr("BYN Catch: starting orbit (%1 turns, %2 m radius)").arg(_turns).arg(_radiusM, 0, 'f', 1));
    // PX4 v1.17 DO_ORBIT does not auto-complete after N turns (param4 unused by orbit task).
    // We command orbit and track completed revolutions locally until the operator selects a
    // detection (handoff) or the requested turns complete (RTL).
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
    if (!_running || _state == State::Stop) {
        return;
    }
    _beginStopTransition(false, tr("BYN Catch: cancelled"));
}

void BynCatchController::_resetProgress()
{
    _lastBearingDeg = qQNaN();
    _accumulatedDeg = 0.0;
    _turnTracking = false;
    _rtlSent = false;

    if (!qFuzzyIsNull(_turnsCompleted)) {
        _turnsCompleted = 0.0;
        emit turnsCompletedChanged();
    } else {
        _turnsCompleted = 0.0;
    }
}

void BynCatchController::_clearCatchObjects()
{
    _vision.reset();
    _adapter = nullptr;
}

void BynCatchController::_clearMailbox()
{
    std::lock_guard<std::mutex> lock(_mailboxMutex);
    _mailbox.reset();
}

void BynCatchController::_cleanup(bool stopFailsafe)
{
    if (stopFailsafe) {
        _failsafeTimer.stop();
    }
    _controlTimer.stop();
    _guidanceTimer.stop();
    _streamTimer.stop();
    _streamingActive = false;
    _turnTracking = false;
    _offboardRequested = false;
    _offboardConfirmed = false;
    _stopKind = StopKind::None;
    _clearCatchObjects();
    _clearMailbox();
    _hasValidObservation = false;
    _latestObservationLost = false;

    if (_state != State::Idle) {
        _state = State::Idle;
        emit stateNameChanged();
    }

    if (_running) {
        _running = false;
        emit runningChanged();
    }
    BynCatchStatus::instance()->setRunning(false);
}

void BynCatchController::_setState(State state)
{
    if (_state == state) {
        return;
    }
    _state = state;
    emit stateNameChanged();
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
    if (!_running || _rtlSent || _state == State::Stop) {
        return;
    }
    _rtlSent = true;
    _beginStopTransition(true, reason);
}

void BynCatchController::_beginCatchHandoff()
{
    if (!_running || (_state != State::OrbitSearch && _state != State::PositionSearch)) {
        return;
    }

    _turnTracking = false;
    _setState(State::CatchHandoff);
    _setStatus(tr("BYN Catch: handoff to Offboard"));

    _clearMailbox();
    _hasValidObservation = false;
    _latestObservationLost = false;
    _offboardRequested = false;
    _offboardConfirmed = false;
    _stopKind = StopKind::None;
    _seedVelocity = {};
    _blendStartedAt = {};

    try {
        byn::VisionPngConfig config = buildVisionPngConfig();
        _visionCoastTimeoutSeconds = config.coast_thresh_timeout_seconds;
        _visionDetectionTimeoutSeconds = config.detection_timeout_seconds;

        auto adapter = std::make_unique<BynVehicleAdapter>(_vehicle());
        _adapter = adapter.get();
        _adapter->setCatchActive(true);
        _vision = std::make_unique<byn::VisionPngFollower>(std::move(adapter), std::move(config));
        _vision->begin_tracking();
    } catch (const std::exception& error) {
        qWarning() << "BynCatchController: failed to initialize vision follower" << error.what();
        _adapter = nullptr;
        _vision.reset();
        _beginStopTransition(false, tr("BYN Catch: failed to initialize vision follower (%1)").arg(QString::fromUtf8(error.what())));
        return;
    } catch (...) {
        qWarning() << "BynCatchController: failed to initialize vision follower";
        _adapter = nullptr;
        _vision.reset();
        _beginStopTransition(false, tr("BYN Catch: failed to initialize vision follower"));
        return;
    }

    _handoffStartedAt = std::chrono::steady_clock::now();
    _streamingActive = true;
    _streamTimer.start();
    _controlTimer.start();
    _guidanceTimer.stop();
}

void BynCatchController::_handleHandoffTick()
{
    if (!_vehicleFlying()) {
        _beginStopTransition(false, tr("BYN Catch: vehicle stopped flying while handing off"));
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    if (!_offboardRequested) {
        if (now - _handoffStartedAt >= kWarmupDuration) {
            _offboardRequested = true;
            _offboardRequestedAt = now;
            _offboardDeadline = now + kOffboardTimeout;
            if (_adapter) {
                _adapter->enterGuidedVelocityControl();
            } else if (Vehicle* vehicle = _vehicle()) {
                vehicle->enterGuidedVelocityControl();
            }
            _setStatus(tr("BYN Catch: requesting Offboard"));
        }
        return;
    }

    if (_offboardConfirmed) {
        return;
    }

    if (_vehicleGuidedVelocityActive()) {
        _offboardConfirmed = true;
        _blendStartedAt = now;
        _catchTrackingStartedAt = now;
        if (!_hasValidObservation) {
            _lastValidObservationAt = now;
        }
        _latestObservationLost = false;
        _setState(State::CatchTracking);
        _setStatus(tr("BYN Catch: tracking"));
        _guidanceTimer.start();
    } else if (now >= _offboardDeadline) {
        _beginStopTransition(false, tr("BYN Catch: Offboard handoff timeout"));
    }
}

bool BynCatchController::_consumeObservation()
{
    std::optional<byn::DetectionObservation> observation;
    {
        std::lock_guard<std::mutex> lock(_mailboxMutex);
        if (!_mailbox) {
            return false;
        }
        observation = _mailbox;
        _mailbox.reset();
    }

    if (_state != State::CatchTracking && _state != State::Coast) {
        return false;
    }
    if (!_vision) {
        return false;
    }

    _vision->on_detection(*observation);
    if (observation->width >= 0) {
        _hasValidObservation = true;
        _latestObservationLost = false;
        _lastValidObservationAt = observation->received_at;
    } else {
        _latestObservationLost = true;
    }
    return true;
}

void BynCatchController::_handleTrackingTick()
{
    if (!_vision) {
        _beginStopTransition(false, tr("BYN Catch: vision follower unavailable"));
        return;
    }

    _consumeObservation();
    _vision->control_tick();

    const auto now = std::chrono::steady_clock::now();
    if (_state == State::CatchTracking) {
        const auto detectionTimeout = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(_visionDetectionTimeoutSeconds));
        const bool timedOut = _hasValidObservation
            ? (now - _lastValidObservationAt > detectionTimeout)
            : (now - _catchTrackingStartedAt > detectionTimeout);
        if (_latestObservationLost || timedOut) {
            _setState(State::Coast);
            _coastReferenceAt = _hasValidObservation ? _lastValidObservationAt : now;
            _setStatus(tr("BYN Catch: vision lost, coasting"));
        }
    } else if (_state == State::Coast) {
        if (!_latestObservationLost && _hasValidObservation) {
            _setState(State::CatchTracking);
            _setStatus(tr("BYN Catch: tracking"));
        } else {
            const auto coastTimeout = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double>(_visionCoastTimeoutSeconds));
            if (now - _coastReferenceAt >= coastTimeout) {
                _setState(State::HoverLost);
                _setStatus(tr("BYN Catch: vision lost, hovering"));
            }
        }
    }
}

void BynCatchController::_requestHoldMode(Vehicle* vehicle)
{
    if (!vehicle) {
        return;
    }
    vehicle->leaveGuidedVelocityControl();
}

void BynCatchController::_requestRtlMode(Vehicle* vehicle)
{
    if (!vehicle) {
        return;
    }
    QString mode = vehicle->rtlFlightMode();
    if (_vehicleSupportsSmartRtl()) {
        const QString smartMode = vehicle->smartRTLFlightMode();
        if (!smartMode.isEmpty()) {
            mode = smartMode;
        }
    }
    if (!mode.isEmpty() && vehicle->setProperty("flightMode", mode)) {
        return;
    }
    QMetaObject::invokeMethod(vehicle, "guidedModeRTL", Q_ARG(bool, _vehicleSupportsSmartRtl()));
}

void BynCatchController::_beginStopTransition(bool rtl, const QString& reason)
{
    if (!_running || _state == State::Stop) {
        return;
    }

    const State previousState = _state;
    const auto now = std::chrono::steady_clock::now();
    _stopKind = rtl ? StopKind::Rtl : StopKind::Hold;
    _stopRequestedAt = now;
    _stopLastRetryAt = now;
    _setState(State::Stop);
    _turnTracking = false;
    _setStatus(reason);
    _failsafeTimer.stop();
    _guidanceTimer.stop();

    // Stop the detector and clear the tracked red box/overlay as soon as the
    // catch is cancelled or leaves tracking.
    BynCatchStatus::instance()->setRunning(false);
    if (_adapter) {
        _adapter->setCatchActive(false);
    }

    Vehicle* vehicle = _vehicle();
    if (_streamingActive) {
        const bool treatAsExternal = _vehicleGuidedVelocityActive() || _offboardRequested ||
            (vehicle && _isOffboardMode(vehicle->flightMode()));
        if (treatAsExternal) {
            if (rtl) {
                _requestRtlMode(vehicle);
            } else {
                _requestHoldMode(vehicle);
            }
            // Keep streaming (zero velocity) until Hold/RTL is confirmed or the
            // vehicle has left Offboard. Never stop the stream while still in Offboard.
            _controlTimer.start();
            _streamTimer.start();
            return;
        }

        _streamTimer.stop();
        _streamingActive = false;
        if (rtl) {
            _requestRtlMode(vehicle);
        } else {
            _requestHoldMode(vehicle);
        }
        _controlTimer.stop();
        _cleanup(true);
        return;
    }

    if (rtl) {
        _requestRtlMode(vehicle);
    } else if (previousState != State::PositionSearch) {
        _requestHoldMode(vehicle);
    }
    _controlTimer.stop();
    _cleanup(true);
}

void BynCatchController::_handleStopTick()
{
    if (_state != State::Stop) {
        return;
    }

    Vehicle* vehicle = _vehicle();
    if (!vehicle) {
        _cleanup(true);
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const QString mode = vehicle->flightMode();
    const bool guidedActive = vehicle->guidedVelocityControlActive() || _isOffboardMode(mode);

    QString targetMode;
    if (_stopKind == StopKind::Rtl) {
        targetMode = _vehicleSupportsSmartRtl() ? vehicle->smartRTLFlightMode() : QString();
        if (targetMode.isEmpty()) {
            targetMode = vehicle->rtlFlightMode();
        }
    } else {
        targetMode = vehicle->pauseFlightMode();
    }

    bool confirmed = !targetMode.isEmpty() && mode == targetMode;
    if (!confirmed && !guidedActive && !mode.isEmpty() && !_isOffboardMode(mode) &&
        (now - _stopRequestedAt) > kStopFallbackGrace) {
        confirmed = true;
    }

    if (confirmed) {
        _streamTimer.stop();
        _streamingActive = false;
        _cleanup(true);
        return;
    }

    if (now - _stopLastRetryAt >= kStopRetryInterval) {
        _stopLastRetryAt = now;
        if (_stopKind == StopKind::Rtl) {
            _requestRtlMode(vehicle);
        } else {
            _requestHoldMode(vehicle);
        }
    }
}

void BynCatchController::_streamVelocitySetpoint()
{
    if (!_running || !_streamingActive) {
        return;
    }
    Vehicle* vehicle = _vehicle();
    if (!vehicle) {
        return;
    }

    byn::VelocityYawRateSetpoint output{};
    switch (_state) {
    case State::CatchHandoff: {
        if (_adapter && !_offboardConfirmed) {
            const byn::FollowerState state = _adapter->state();
            _seedVelocity.vx = state.horizontal_velocity_valid ? state.vx : 0.0f;
            _seedVelocity.vy = state.horizontal_velocity_valid ? state.vy : 0.0f;
            _seedVelocity.vz = state.vertical_velocity_valid ? state.vz : 0.0f;
        }
        output.vx = _seedVelocity.vx;
        output.vy = _seedVelocity.vy;
        output.vz = _seedVelocity.vz;
        output.yaw_rate = 0.0f;
        break;
    }
    case State::CatchTracking:
    case State::Coast: {
        byn::VelocityYawRateSetpoint target{};
        if (_adapter && _adapter->hasVelocitySetpoint()) {
            target = _adapter->latestVelocitySetpoint();
        }
        double blend = 1.0;
        if (_blendStartedAt != std::chrono::steady_clock::time_point{}) {
            const double elapsed = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - _blendStartedAt).count();
            blend = std::clamp(elapsed / kBlendDurationSeconds, 0.0, 1.0);
        }
        output.vx = static_cast<float>((1.0 - blend) * _seedVelocity.vx + blend * target.vx);
        output.vy = static_cast<float>((1.0 - blend) * _seedVelocity.vy + blend * target.vy);
        output.vz = static_cast<float>((1.0 - blend) * _seedVelocity.vz + blend * target.vz);
        output.yaw_rate = static_cast<float>(blend * target.yaw_rate);
        break;
    }
    case State::HoverLost:
    case State::Stop:
    case State::OrbitSearch:
    case State::PositionSearch:
    case State::Idle:
    default:
        output = {};
        break;
    }

    if (_adapter) {
        _adapter->sendGuidedVelocityYawRate(output.vx, output.vy, output.vz, output.yaw_rate);
    } else {
        vehicle->sendGuidedVelocityYawRate(output.vx, output.vy, output.vz, output.yaw_rate);
    }
}

void BynCatchController::_handleProgress(const QGeoCoordinate& coord)
{
    if (!_running || _rtlSent || _state != State::OrbitSearch ||
        !_activeVehicle || !coord.isValid() || !_centerCoord.isValid()) {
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
    if (!_turnTracking) {
        if (distanceM >= qMax(_radiusM * 0.5, 0.5)) {
            _turnTracking = true;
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

Vehicle* BynCatchController::_vehicle() const
{
    return qobject_cast<Vehicle*>(_activeVehicle.data());
}

bool BynCatchController::_vehicleFlying() const
{
    return _activeVehicle && _activeVehicle->property("flying").toBool();
}

bool BynCatchController::_vehicleGuidedVelocityActive() const
{
    const Vehicle* vehicle = _vehicle();
    return vehicle && vehicle->guidedVelocityControlActive();
}

bool BynCatchController::_isOffboardMode(const QString& mode) const
{
    return mode.compare(QStringLiteral("Offboard"), Qt::CaseInsensitive) == 0;
}

bool BynCatchController::_vehicleSupportsGuidedVelocityControl() const
{
    const Vehicle* vehicle = _vehicle();
    return vehicle && vehicle->supportsGuidedVelocityControl();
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

bool BynCatchController::_vehicleSupportsSmartRtl() const
{
    if (!_activeVehicle) {
        return false;
    }

    QObject* vehicleSupports = qvariant_cast<QObject*>(_activeVehicle->property("supports"));
    return vehicleSupports && vehicleSupports->property("smartRTL").toBool();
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


void BynCatchController::_onVehicleCoordinateChanged()
{
    _handleProgress(_vehicleCoordinate());
}

void BynCatchController::_onVehicleMavCommandResult(int /*vehicleId*/, int /*component*/, int command, int result, int /*failureCode*/)
{
    if (!_running || _state == State::Stop) {
        return;
    }

    if (command == kMavCmdDoOrbit) {
        if (result != kMavResultAccepted && !_positionSearch) {
            _beginStopTransition(false, tr("BYN Catch: orbit command rejected (%1), cancelling").arg(result));
        }
        return;
    }

    if (command == kMavCmdDoSetMode && _state == State::CatchHandoff &&
        _offboardRequested && result != kMavResultAccepted) {
        _beginStopTransition(false, tr("BYN Catch: Offboard request rejected (%1)").arg(result));
    }
}

void BynCatchController::_onVehicleFlyingChanged()
{
    if (_running && _activeVehicle && !_vehicleFlying() && _state != State::Stop) {
        _beginStopTransition(false, tr("BYN Catch: vehicle stopped flying, cancelling"));
    }
}

void BynCatchController::_onVehicleFlightModeChanged(const QString& flightMode)
{
    if (!_running || _state == State::Stop || _state == State::Idle) {
        return;
    }

    Vehicle* vehicle = _vehicle();
    const QString holdMode = vehicle ? vehicle->pauseFlightMode() : QString();
    const bool isHoldMode = !holdMode.isEmpty() && flightMode == holdMode;

    if (_state == State::PositionSearch) {
        // Position search is flown manually; mode changes belong to the operator.
        return;
    }

    if (_state == State::OrbitSearch) {
        // Orbit start may itself change the mode; only treat an explicit switch
        // to Hold during orbit search as a manual stop.
        if (isHoldMode) {
            _beginStopTransition(false, tr("BYN Catch: manual stop"));
        }
        return;
    }

    if (_isOffboardMode(flightMode) || _vehicleGuidedVelocityActive()) {
        return;
    }

    if (isHoldMode) {
        _streamTimer.stop();
        _streamingActive = false;
        _cleanup(true);
        return;
    }

    _beginStopTransition(false, tr("BYN Catch: manual stop"));
}

void BynCatchController::_onFailsafeTimeout()
{
    if (_running && !_rtlSent) {
        _finishAndRtl(tr("BYN Catch: failsafe timeout reached, returning home"));
    }
}

void BynCatchController::_onStatusTrackingChanged()
{
    if (!_running) {
        return;
    }
    BynCatchStatus* status = BynCatchStatus::instance();
    if (status->tracking() && (_state == State::OrbitSearch || _state == State::PositionSearch)) {
        _beginCatchHandoff();
    }
}

void BynCatchController::_onStatusTrackingObservation(
    quint64 /*sequence*/, const QVariantMap& box, bool lost, qint64 stampNs)
{
    if (!_running || _state == State::Stop || _state == State::Idle ||
        _state == State::OrbitSearch || _state == State::PositionSearch) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const qint64 nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        now.time_since_epoch()).count();
    qint64 safeStampNs = stampNs;
    if (safeStampNs <= 0 || safeStampNs > nowNs) {
        safeStampNs = nowNs;
    }

    byn::DetectionObservation observation;
    observation.received_at = now;
    observation.stamp_sec = static_cast<int32_t>(safeStampNs / 1000000000LL);
    observation.stamp_nanosec = static_cast<uint32_t>(safeStampNs % 1000000000LL);

    if (lost || box.isEmpty() || box.value(QStringLiteral("width")).toDouble() <= 0.0 ||
        box.value(QStringLiteral("height")).toDouble() <= 0.0) {
        observation.x = 0;
        observation.y = 0;
        observation.width = -1;
        observation.height = 0;
    } else {
        BynCatchStatus* status = BynCatchStatus::instance();
        const double imageWidth = box.contains(QStringLiteral("imageWidth"))
            ? box.value(QStringLiteral("imageWidth")).toDouble()
            : static_cast<double>(status ? status->frameWidth() : 0);
        const double imageHeight = box.contains(QStringLiteral("imageHeight"))
            ? box.value(QStringLiteral("imageHeight")).toDouble()
            : static_cast<double>(status ? status->frameHeight() : 0);
        const double fallbackWidth = imageWidth > 0.0 ? imageWidth : 640.0;
        const double fallbackHeight = imageHeight > 0.0 ? imageHeight : 480.0;

        double pixelX = 0.0;
        double pixelY = 0.0;
        double pixelWidth = 0.0;
        double pixelHeight = 0.0;
        if (box.contains(QStringLiteral("pixelX")) && box.contains(QStringLiteral("pixelY")) &&
            box.contains(QStringLiteral("pixelWidth")) && box.contains(QStringLiteral("pixelHeight"))) {
            pixelX = box.value(QStringLiteral("pixelX")).toDouble();
            pixelY = box.value(QStringLiteral("pixelY")).toDouble();
            pixelWidth = box.value(QStringLiteral("pixelWidth")).toDouble();
            pixelHeight = box.value(QStringLiteral("pixelHeight")).toDouble();
        } else {
            pixelX = box.value(QStringLiteral("x")).toDouble() * fallbackWidth;
            pixelY = box.value(QStringLiteral("y")).toDouble() * fallbackHeight;
            pixelWidth = box.value(QStringLiteral("width")).toDouble() * fallbackWidth;
            pixelHeight = box.value(QStringLiteral("height")).toDouble() * fallbackHeight;
        }

        observation.x = std::max(0, static_cast<int>(std::lround(pixelX)));
        observation.y = std::max(0, static_cast<int>(std::lround(pixelY)));
        observation.width = std::max(1, static_cast<int>(std::lround(pixelWidth)));
        observation.height = std::max(1, static_cast<int>(std::lround(pixelHeight)));
    }

    std::lock_guard<std::mutex> lock(_mailboxMutex);
    _mailbox = observation;
}

void BynCatchController::_onStatusTrackingInitFailed(const QString& reason)
{
    if (!_running || _state == State::Stop || _state == State::Idle) {
        return;
    }
    if (_state == State::PositionSearch || _state == State::CatchHandoff ||
        _state == State::CatchTracking || _state == State::Coast ||
        _state == State::HoverLost) {
        _beginStopTransition(false, tr("BYN Catch: tracker init failed (%1)").arg(reason));
    }
}

void BynCatchController::_onControlTick()
{
    if (!_running) {
        return;
    }

    switch (_state) {
    case State::CatchHandoff:
        _handleHandoffTick();
        break;
    case State::CatchTracking:
    case State::Coast:
        _handleTrackingTick();
        break;
    case State::HoverLost: {
        std::lock_guard<std::mutex> lock(_mailboxMutex);
        _mailbox.reset();
        break;
    }
    case State::Stop:
        _handleStopTick();
        break;
    case State::Idle:
    case State::OrbitSearch:
    case State::PositionSearch:
        break;
    }
}

void BynCatchController::_onGuidanceTick()
{
    if (!_running || !_vision) {
        return;
    }
    if (_state != State::CatchTracking && _state != State::Coast) {
        return;
    }
    _consumeObservation();
    _vision->guidance_tick();
}

void BynCatchController::_onStreamTick()
{
    _streamVelocitySetpoint();
}
