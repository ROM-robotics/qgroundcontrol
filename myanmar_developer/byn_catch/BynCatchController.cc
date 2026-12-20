#include "BynCatchController.h"
#include "BynCatchStatus.h"
#include "BynVehicleAdapter.h"
#include "byn/vision_png_follower.hpp"
#include "byn/debug_log.hpp"
#include "byn_drone_detector/debug_log.hpp"

#include "Vehicle.h"

#include <QtCore/QMetaObject>
#include <QtCore/QDebug>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonParseError>
#include <QtCore/QtMath>
#include <QtMath>
#include <QtQml/QQmlProperty>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <sstream>

#ifdef QGC_BYN_CSV_LOG
#include <byn/csv_writer.hpp>
#endif

namespace {

constexpr int kMavCmdDoOrbit = 34;          // MAV_CMD_DO_ORBIT
constexpr int kMavCmdDoSetMode = 176;       // MAV_CMD_DO_SET_MODE
constexpr int kMavResultAccepted = 0;       // MAV_RESULT_ACCEPTED

constexpr auto kWarmupDuration = std::chrono::milliseconds(200);
constexpr auto kOffboardTimeout = std::chrono::milliseconds(2000);
constexpr auto kStopRetryInterval = std::chrono::milliseconds(500);
constexpr auto kStopFallbackGrace = std::chrono::milliseconds(300);
constexpr const char* kDefaultCaptureFilePath = "/tmp/byn_catch_capture.json";
constexpr double kBlendDurationSeconds = 0.4;

QString captureFilePath()
{
    const QString configured = qEnvironmentVariable("BYN_CATCH_CAPTURE_FILE");
    return configured.isEmpty() ? QString::fromLatin1(kDefaultCaptureFilePath) : configured;
}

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
    // Lower horizontal authority for upward-camera tracking: high tilt/accel
    // used to push the target out through the lower image edge.
    config.horizontal_speed = 3.0;
    config.position_mode_horizontal_speed = 3.0;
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
    // Upward camera: yaw is image roll, not target centering; lock yaw rate
    // to zero and guard downward climb so the target stays inside the FOV.
    config.yaw_control_enabled = false;
    config.fov_guard_enabled = true;
    config.fov_guard_start_ratio = 0.50;
    config.fov_guard_full_ratio = 0.85;
    config.fov_guard_min_climb_scale = 0.15;
    config.fov_guard_descent_start_ratio = 0.25;
    config.fov_guard_max_descent_mps = 0.5;
    // Close-target climb-through: the capture pocket is below the catcher
    // body, so near the end the drone must keep climbing instead of being
    // pushed into descent by the FOV guard.
    config.terminal_climb_through_enabled = true;
    config.terminal_climb_through_width_ratio = 0.15;
    config.terminal_climb_through_centered_width_ratio = 0.08;
    config.terminal_climb_through_centered_error_ratio = 0.50;
    config.terminal_climb_through_center_full_ratio = 0.40;
    config.terminal_climb_through_center_stop_ratio = 0.75;
    config.terminal_climb_through_saturation_ratio = 0.90;
    config.terminal_climb_through_min_climb_mps = 1.0;
    // Demo catch runs to the ground-truth capture zone; the 0.25 bbox-width
    // vertical latch is disabled by pushing its trigger to full frame width.
    config.stop_width_ratio = 1.0;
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

    _captureTimer.setInterval(100);
    connect(&_captureTimer, &QTimer::timeout, this, &BynCatchController::_onCapturePoll);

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
#ifdef QGC_BYN_CSV_LOG
    _stopCsvLog("destructor");
#endif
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
    case State::Caught: return QStringLiteral("CAUGHT");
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
        BYN_DEBUG_CATCH("start rejected canActivate=false");
        return false;
    }

    BYN_DEBUG_CATCH("start requested positionSearch=" << _positionSearch
        << " radiusM=" << _radiusM << " turns=" << _turns
        << " speedMps=" << _speedMps << " failsafeTimeoutMin=" << _failsafeTimeoutMin);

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
    if (_caught) {
        _caught = false;
        emit caughtChanged();
    }
    BynCatchStatus::instance()->setCaught(false);

    _captureFilePath = captureFilePath();
    const QFileInfo captureInfo(_captureFilePath);
    _captureFileLastMtimeMs = captureInfo.exists()
        ? captureInfo.lastModified().toMSecsSinceEpoch() : -1;
    _captureFileLastSize = captureInfo.exists() ? captureInfo.size() : -1;
    _captureTimer.start();

    _setState(_positionSearch ? State::PositionSearch : State::OrbitSearch);
    emit runningChanged();
    BynCatchStatus::instance()->setRunning(true);
    BYN_DEBUG_CATCH("started state=" << stateName().toStdString());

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
    BYN_DEBUG_CATCH("cancel requested state=" << stateName().toStdString());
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
#ifdef QGC_BYN_CSV_LOG
    _stopCsvLog("cleanup");
#endif
    if (stopFailsafe) {
        _failsafeTimer.stop();
    }
    _controlTimer.stop();
    _guidanceTimer.stop();
    _streamTimer.stop();
    _captureTimer.stop();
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
    if (_caught) {
        _caught = false;
        emit caughtChanged();
    }
    BynCatchStatus* status = BynCatchStatus::instance();
    status->setRunning(false);
    status->setCaught(false);
}

void BynCatchController::_setState(State state)
{
    if (_state == state) {
        return;
    }
#ifdef QGC_BYN_CSV_LOG
    // Keep the CSV open through HOVER_LOST so a late ground-truth capture still
    // writes its final caught=1 row; cancel/failsafe/cleanup closes it.
    const bool wasCsvState = _state == State::CatchTracking ||
        _state == State::Coast || _state == State::HoverLost;
    const bool isCsvState = state == State::CatchTracking ||
        state == State::Coast || state == State::HoverLost;
    if (wasCsvState && !isCsvState) {
        _stopCsvLog("state_change");
    }
#endif
    _state = state;
    if (state == State::HoverLost || state == State::Caught) {
        // Stop detector/tracker/overlay as soon as PNG loses the target or the
        // simulator reports a ground-truth capture. The controller keeps
        // streaming zero hover setpoints in Offboard, but the tracker must not
        // drift onto background after tracking ends.
        BynCatchStatus::instance()->setRunning(false);
    }
    BYN_DEBUG_CATCH("state=" << stateName().toStdString());
    emit stateNameChanged();
}

void BynCatchController::_setStatus(const QString& text)
{
    if (_statusText == text) {
        return;
    }
    _statusText = text;
    BYN_DEBUG_CATCH("status=\"" << text.toStdString() << "\"");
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

    BYN_DEBUG_CATCH("begin handoff from state=" << stateName().toStdString());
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
    BYN_DEBUG_CATCH("handoff timers started coastTimeout=" << _visionCoastTimeoutSeconds
        << " detectionTimeout=" << _visionDetectionTimeoutSeconds);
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
            BYN_DEBUG_CATCH("requesting Offboard");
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
        BYN_DEBUG_CATCH("Offboard confirmed");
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
            _coastEnteredAt = now;
            _setStatus(tr("BYN Catch: vision lost, coasting"));
        }
    } else if (_state == State::Coast) {
        const bool freshValidObservation = _hasValidObservation &&
            !_latestObservationLost &&
            _lastValidObservationAt > _coastEnteredAt;
        if (freshValidObservation) {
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

void BynCatchController::_handleCaught(const QString& bodyName, double simTimeSec)
{
    if (!_running || _caught || _state == State::Idle || _state == State::Stop) {
        return;
    }

    _caught = true;
    emit caughtChanged();
    BynCatchStatus* status = BynCatchStatus::instance();
    status->setCaught(true);
    BYN_DEBUG_CATCH("ground truth caught body=\"" << bodyName.toStdString()
        << "\" sim_time_s=" << simTimeSec
        << " state=" << stateName().toStdString());
#ifdef QGC_BYN_CSV_LOG
    // Always emit the final caught=1 row, even if the catch is reported while
    // hovering lost or before tracking started.
    _logCsvRow(_csvLastSentVx, _csvLastSentVy, _csvLastSentVz,
               _csvLastSentYawRate, _csvLastBlend);
    _stopCsvLog("caught");
#endif
    _captureTimer.stop();
    _controlTimer.stop();
    _guidanceTimer.stop();
    _clearMailbox();
    _hasValidObservation = false;
    _latestObservationLost = false;
    status->setRunning(false);
    _setStatus(tr("BYN Catch: target caught"));
    _setState(State::Caught);
    if (_streamingActive) {
        // Keep sending zero velocity in Offboard until Position mode is
        // confirmed, then release control to the operator for manual return.
        _streamTimer.start();
    }
    if (Vehicle* vehicle = _vehicle()) {
        _requestPositionMode(vehicle);
    }
}

void BynCatchController::_requestHoldMode(Vehicle* vehicle)
{
    if (!vehicle) {
        return;
    }
    vehicle->leaveGuidedVelocityControl();
}

void BynCatchController::_requestPositionMode(Vehicle* vehicle)
{
    if (!vehicle) {
        return;
    }
    const bool requested = vehicle->setProperty("flightMode", QStringLiteral("Position"));
    BYN_DEBUG_CATCH("request Position mode result=" << requested);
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
    BYN_DEBUG_CATCH("stop transition rtl=" << rtl
        << " previousState=" << stateName().toStdString()
        << " reason=\"" << reason.toStdString() << "\"");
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
        BYN_DEBUG_CATCH("stop confirmed mode=" << mode.toStdString()
            << " target=" << targetMode.toStdString());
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
#ifdef QGC_BYN_CSV_LOG
    double csvBlend = 1.0;
#endif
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
#ifdef QGC_BYN_CSV_LOG
        csvBlend = blend;
#endif
        output.vx = static_cast<float>((1.0 - blend) * _seedVelocity.vx + blend * target.vx);
        output.vy = static_cast<float>((1.0 - blend) * _seedVelocity.vy + blend * target.vy);
        output.vz = static_cast<float>((1.0 - blend) * _seedVelocity.vz + blend * target.vz);
        output.yaw_rate = static_cast<float>(blend * target.yaw_rate);
        break;
    }
    case State::HoverLost:
    case State::Caught:
    case State::Stop:
    case State::OrbitSearch:
    case State::PositionSearch:
    case State::Idle:
    default:
        output = {};
        break;
    }

#ifdef ROM_DEBUG
    const auto debugNow = std::chrono::steady_clock::now();
    if (_debugFreqWindowStart.time_since_epoch().count() == 0 ||
        debugNow - _debugLastStreamAt > std::chrono::milliseconds(500)) {
        _debugFreqWindowStart = debugNow;
        _debugLastStreamAt = debugNow;
        _debugStreamSends = 0;
        _debugGuidanceTicks = 0;
        _debugControlTicks = 0;
        _debugIntervalSumMs = 0.0;
        _debugIntervalMinMs = 0.0;
        _debugIntervalMaxMs = 0.0;
    }
    if (_debugStreamSends > 0) {
        const double dtMs = std::chrono::duration<double, std::milli>(
            debugNow - _debugLastStreamAt).count();
        _debugIntervalSumMs += dtMs;
        _debugIntervalMinMs = (_debugStreamSends == 1)
            ? dtMs : std::min(_debugIntervalMinMs, dtMs);
        _debugIntervalMaxMs = std::max(_debugIntervalMaxMs, dtMs);
    }
    _debugLastStreamAt = debugNow;
    ++_debugStreamSends;

    const double windowSec = std::chrono::duration<double>(
        debugNow - _debugFreqWindowStart).count();
    if (windowSec >= 1.0) {
        const double streamHz = static_cast<double>(_debugStreamSends) / windowSec;
        const double guidanceHz = static_cast<double>(_debugGuidanceTicks) / windowSec;
        const double controlHz = static_cast<double>(_debugControlTicks) / windowSec;
        const int intervalCount = _debugStreamSends - 1;
        const double avgMs = intervalCount > 0
            ? _debugIntervalSumMs / intervalCount : 0.0;
        BYN_DEBUG_CATCH("freq stream_hz=" << streamHz
            << " sends=" << _debugStreamSends
            << " window_ms=" << windowSec * 1000.0
            << " avg_ms=" << avgMs
            << " min_ms=" << (intervalCount > 0 ? _debugIntervalMinMs : 0.0)
            << " max_ms=" << (intervalCount > 0 ? _debugIntervalMaxMs : 0.0)
            << " guidance_hz=" << guidanceHz
            << " control_hz=" << controlHz
            << " state=" << stateName().toStdString()
            << " vx=" << output.vx << " vy=" << output.vy
            << " vz=" << output.vz << " yaw_rate=" << output.yaw_rate);
        _debugFreqWindowStart = debugNow;
        _debugStreamSends = 0;
        _debugGuidanceTicks = 0;
        _debugControlTicks = 0;
        _debugIntervalSumMs = 0.0;
        _debugIntervalMinMs = 0.0;
        _debugIntervalMaxMs = 0.0;
    }
#endif

#ifdef QGC_BYN_CSV_LOG
    _csvLastSentVx = output.vx;
    _csvLastSentVy = output.vy;
    _csvLastSentVz = output.vz;
    _csvLastSentYawRate = output.yaw_rate;
    _csvLastBlend = csvBlend;
#endif
    if (_adapter) {
        _adapter->sendGuidedVelocityYawRate(output.vx, output.vy, output.vz, output.yaw_rate);
    } else {
        vehicle->sendGuidedVelocityYawRate(output.vx, output.vy, output.vz, output.yaw_rate);
    }
#ifdef QGC_BYN_CSV_LOG
    if (_state == State::CatchTracking || _state == State::Coast) {
        _logCsvRow(output.vx, output.vy, output.vz, output.yaw_rate, csvBlend);
    }
#endif
}

#ifdef QGC_BYN_CSV_LOG
void BynCatchController::_ensureCsvLog()
{
    if (_csvWriter) {
        return;
    }

    QString dirPath = qEnvironmentVariable("BYN_PNG_CSV_DIR");
    QDir dir = dirPath.isEmpty() ? QDir::current() : QDir(dirPath);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        BYN_DEBUG_FOLLOWER_PNG("csv open failed dir=\"" << dir.absolutePath().toStdString() << "\"");
        _csvWriter = std::make_unique<byn::CsvWriter>();
        return;
    }

    const QString fileName = QStringLiteral("byn_png_%1.csv").arg(
        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));
    _csvPath = dir.absoluteFilePath(fileName);
    const std::string header =
        "time_s,frame_seq,state,flight_mode,bbox_found,bbox_lost,"
        "bbox_x_px,bbox_y_px,bbox_w_px,bbox_h_px,image_w,image_h,"
        "bbox_w_ratio,bbox_h_ratio,tracker_confidence,"
        "obs_age_ms,obs_fresh,"
        "roll_rad,pitch_rad,yaw_rad,vehicle_vx,vehicle_vy,vehicle_vz,"
        "vehicle_z_m,vehicle_vel_valid,"
        "ex_px,ey_px,los_v,los_z,desired_v,desired_z,"
        "png_vx,png_vy,png_vz,png_yaw_rate,"
        "vz_png_only,vz_pid_correction,vz_latch,"
        "sent_vx,sent_vy,sent_vz,sent_yaw_rate,blend,"
        "caught,caught_time_s,fov_guard_scale";

    _csvWriter = std::make_unique<byn::CsvWriter>();
    const auto result = _csvWriter->ensure_open(_csvPath.toStdString(), header);
    if (result == byn::CsvWriter::OpenResult::Failed) {
        BYN_DEBUG_FOLLOWER_PNG("csv open failed path=\"" << _csvPath.toStdString() << "\"");
        return;
    }
    _csvOpen = true;
    _csvRows = 0;
    _csvStartTime = std::chrono::steady_clock::now();
    if (BynCatchStatus* status = BynCatchStatus::instance()) {
        _csvImageW = status->frameWidth();
        _csvImageH = status->frameHeight();
    }
    BYN_DEBUG_FOLLOWER_PNG("csv open path=\"" << _csvPath.toStdString() << "\"");
}

void BynCatchController::_logCsvRow(
    float sentVx, float sentVy, float sentVz, float sentYawRate, double blend)
{
    _ensureCsvLog();
    if (!_csvOpen || !_csvWriter) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    byn::GuidanceTelemetry tel{};
    bool altitudeHoldLatched = false;
    if (_vision) {
        tel = _vision->telemetry();
        altitudeHoldLatched = _vision->altitude_hold_latched();
    }
    const double timeSec = std::chrono::duration<double>(now - _csvStartTime).count();
    const double caughtTimeSec = _caught ? timeSec : -1.0;
    const double bboxWRatio = _csvImageW > 0
        ? static_cast<double>(_csvObsW) / static_cast<double>(_csvImageW) : 0.0;
    const double bboxHRatio = _csvImageH > 0
        ? static_cast<double>(_csvObsH) / static_cast<double>(_csvImageH) : 0.0;
    const double obsAgeMs = _csvObsReceivedAt.time_since_epoch().count() != 0
        ? std::max(0.0, std::chrono::duration<double, std::milli>(
              now - _csvObsReceivedAt).count())
        : -1.0;
    const bool obsFresh = _csvObsFound && !_csvObsLost &&
        obsAgeMs >= 0.0 && obsAgeMs <= _visionDetectionTimeoutSeconds * 1000.0;
    byn::FollowerState vehicleState;
    if (_adapter) {
        vehicleState = _adapter->state();
    }
    const bool vehicleVelValid = vehicleState.horizontal_velocity_valid &&
        vehicleState.vertical_velocity_valid;
    Vehicle* vehicle = _vehicle();
    const std::string flightMode = vehicle ? vehicle->flightMode().toStdString() : std::string();

    std::ostringstream row;
    row << std::fixed << std::setprecision(4)
        << timeSec << ','
        << _csvFrameSequence << ','
        << stateName().toStdString() << ','
        << flightMode << ','
        << (_csvObsFound ? 1 : 0) << ','
        << (_csvObsLost ? 1 : 0) << ','
        << _csvObsX << ',' << _csvObsY << ',' << _csvObsW << ',' << _csvObsH << ','
        << _csvImageW << ',' << _csvImageH << ','
        << bboxWRatio << ',' << bboxHRatio << ','
        << _csvConfidence << ','
        << obsAgeMs << ',' << (obsFresh ? 1 : 0) << ','
        << vehicleState.roll << ',' << vehicleState.pitch << ',' << vehicleState.yaw << ','
        << vehicleState.vx << ',' << vehicleState.vy << ',' << vehicleState.vz << ','
        << vehicleState.z << ',' << (vehicleVelValid ? 1 : 0) << ','
        << tel.ex << ',' << tel.ey << ','
        << tel.los_angle_v << ',' << tel.los_angle_z << ','
        << tel.desired_angle_v << ',' << tel.desired_angle_z << ','
        << tel.requested_vx << ',' << tel.requested_vy << ','
        << tel.requested_vz << ',' << tel.yaw_rate << ','
        << tel.vz_png_only << ',' << tel.vz_pid_correction << ','
        << (altitudeHoldLatched ? 1 : 0) << ','
        << sentVx << ',' << sentVy << ',' << sentVz << ',' << sentYawRate << ','
        << blend << ','
        << (_caught ? 1 : 0) << ',' << caughtTimeSec << ','
        << tel.fov_guard_scale;

    _csvWriter->enqueue_row(row.str());
    ++_csvRows;
}

void BynCatchController::_stopCsvLog(const char* reason)
{
    if (!_csvWriter) {
        return;
    }
#ifndef ROM_DEBUG
    Q_UNUSED(reason);
#endif
    const bool wasOpen = _csvOpen;
    _csvWriter->close();
    const bool hadError = _csvWriter->has_error();
#ifndef ROM_DEBUG
    Q_UNUSED(hadError);
#endif
    if (wasOpen) {
        BYN_DEBUG_FOLLOWER_PNG("csv saved path=\"" << _csvPath.toStdString()
            << "\" rows=" << _csvRows
            << " error=" << (hadError ? 1 : 0)
            << " reason=" << (reason ? reason : ""));
    }
    _csvWriter.reset();
    _csvOpen = false;
    _csvRows = 0;
    _csvPath.clear();
}
#endif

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

    BYN_DEBUG_CATCH("mav command=" << command << " result=" << result
        << " state=" << stateName().toStdString());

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

    BYN_DEBUG_CATCH("vehicle mode changed=" << flightMode.toStdString()
        << " state=" << stateName().toStdString());
    Vehicle* vehicle = _vehicle();
    const QString holdMode = vehicle ? vehicle->pauseFlightMode() : QString();
    const bool isHoldMode = !holdMode.isEmpty() && flightMode == holdMode;

    if (_state == State::Caught) {
        if (!flightMode.isEmpty() && !_isOffboardMode(flightMode)) {
            BYN_DEBUG_CATCH("caught release confirmed mode=" << flightMode.toStdString());
            _streamTimer.stop();
            _streamingActive = false;
            _cleanup(true);
            _setStatus(tr("BYN Catch: target caught — manual control"));
        }
        return;
    }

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
        BYN_DEBUG_CATCH("failsafe timeout");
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
        BYN_DEBUG_CATCH("tracking began in search state -> handoff");
        _beginCatchHandoff();
    }
}

void BynCatchController::_onStatusTrackingObservation(
    quint64 sequence, const QVariantMap& box, bool lost, qint64 stampNs)
{
#ifndef QGC_BYN_CSV_LOG
    Q_UNUSED(sequence);
#endif
    if (!_running || _state == State::Stop || _state == State::Idle ||
        _state == State::Caught ||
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

#ifdef QGC_BYN_CSV_LOG
    _csvFrameSequence = sequence;
    _csvObsReceivedAt = observation.received_at;
    _csvObsLost = lost || observation.width < 0;
    _csvObsFound = !_csvObsLost && observation.width > 0 && observation.height > 0;
    if (_csvObsFound) {
        _csvObsX = observation.x;
        _csvObsY = observation.y;
        _csvObsW = observation.width;
        _csvObsH = observation.height;
        _csvConfidence = box.value(QStringLiteral("confidence")).toDouble();
    } else {
        _csvObsX = 0;
        _csvObsY = 0;
        _csvObsW = 0;
        _csvObsH = 0;
        _csvConfidence = 0.0;
    }
    if (box.contains(QStringLiteral("imageWidth"))) {
        _csvImageW = box.value(QStringLiteral("imageWidth")).toInt();
    }
    if (box.contains(QStringLiteral("imageHeight"))) {
        _csvImageH = box.value(QStringLiteral("imageHeight")).toInt();
    }
    if (_csvImageW <= 0 || _csvImageH <= 0) {
        if (BynCatchStatus* status = BynCatchStatus::instance()) {
            _csvImageW = status->frameWidth();
            _csvImageH = status->frameHeight();
        }
    }
#endif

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
#ifdef ROM_DEBUG
    ++_debugControlTicks;
#endif

    switch (_state) {
    case State::CatchHandoff:
        _handleHandoffTick();
        break;
    case State::CatchTracking:
    case State::Coast:
        _handleTrackingTick();
        break;
    case State::HoverLost:
    case State::Caught: {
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
#ifdef ROM_DEBUG
    ++_debugGuidanceTicks;
#endif
    _consumeObservation();
    _vision->guidance_tick();
}

void BynCatchController::_onStreamTick()
{
    _streamVelocitySetpoint();
}

void BynCatchController::_onCapturePoll()
{
    if (!_running || _caught || _captureFilePath.isEmpty()) {
        return;
    }

    const QFileInfo info(_captureFilePath);
    if (!info.exists() || !info.isFile()) {
        return;
    }
    const qint64 mtimeMs = info.lastModified().toMSecsSinceEpoch();
    const qint64 size = info.size();
    if (mtimeMs == _captureFileLastMtimeMs && size == _captureFileLastSize) {
        return;
    }
    _captureFileLastMtimeMs = mtimeMs;
    _captureFileLastSize = size;

    QFile file(_captureFilePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QByteArray payload = file.readAll();
    file.close();

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        BYN_DEBUG_CATCH("capture file parse error=\"" << parseError.errorString().toStdString() << "\"");
        return;
    }
    const QJsonObject object = document.object();
    if (!object.value(QStringLiteral("caught")).toBool(false)) {
        return;
    }
    const QString bodyName = object.value(QStringLiteral("body")).toString();
    const double simTimeSec = object.value(QStringLiteral("time_s")).toDouble(-1.0);
    _handleCaught(bodyName, simTimeSec);
}
