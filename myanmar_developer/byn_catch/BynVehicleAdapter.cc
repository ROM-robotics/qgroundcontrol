#include "BynVehicleAdapter.h"

#include "Fact.h"
#include "Vehicle.h"
#include "VehicleLocalPositionFactGroup.h"

#include <cmath>
#include <utility>

namespace {

constexpr double kDegToRad = M_PI / 180.0;

bool finiteFact(Fact* fact, double* value)
{
    if (!fact) {
        return false;
    }
    bool ok = false;
    const double raw = fact->rawValue().toDouble(&ok);
    if (!ok || !std::isfinite(raw)) {
        return false;
    }
    if (value) {
        *value = raw;
    }
    return true;
}

byn::TimePoint nowSteady()
{
    return std::chrono::steady_clock::now();
}

bool elapsedSince(byn::TimePoint since, std::chrono::milliseconds duration)
{
    if (since == byn::TimePoint{}) {
        return true;
    }
    return nowSteady() - since >= duration;
}

Eigen::Matrix3d rotationBodyFrdToNed(double roll, double pitch, double yaw)
{
    const double cr = std::cos(roll);
    const double sr = std::sin(roll);
    const double cp = std::cos(pitch);
    const double sp = std::sin(pitch);
    const double cy = std::cos(yaw);
    const double sy = std::sin(yaw);

    Eigen::Matrix3d rx;
    rx << 1.0, 0.0, 0.0,
          0.0, cr, -sr,
          0.0, sr, cr;

    Eigen::Matrix3d ry;
    ry << cp, 0.0, sp,
          0.0, 1.0, 0.0,
          -sp, 0.0, cp;

    Eigen::Matrix3d rz;
    rz << cy, -sy, 0.0,
          sy, cy, 0.0,
          0.0, 0.0, 1.0;

    return rz * ry * rx;
}

} // namespace

BynVehicleAdapter::BynVehicleAdapter(Vehicle* vehicle)
    : _vehicle(vehicle)
{
}

void BynVehicleAdapter::setVehicle(Vehicle* vehicle)
{
    _vehicle = vehicle;
}

void BynVehicleAdapter::setCatchActive(bool active)
{
    _catchActive = active;
    if (!active) {
        resetCommandState();
    }
}

byn::FollowerState BynVehicleAdapter::state() const
{
    byn::FollowerState state;
    Vehicle* vehicle = _vehicle.data();
    if (!vehicle) {
        return state;
    }

    double rollDeg = 0.0;
    double pitchDeg = 0.0;
    double headingDeg = 0.0;
    const bool haveRoll = finiteFact(vehicle->roll(), &rollDeg);
    const bool havePitch = finiteFact(vehicle->pitch(), &pitchDeg);
    const bool haveHeading = finiteFact(vehicle->heading(), &headingDeg);
    if (haveRoll && havePitch && haveHeading) {
        state.roll = rollDeg * kDegToRad;
        state.pitch = pitchDeg * kDegToRad;
        state.yaw = std::remainder(headingDeg * kDegToRad, 2.0 * M_PI);
        state.body_to_ned = rotationBodyFrdToNed(state.roll, state.pitch, state.yaw);
    }

    if (auto* local = qobject_cast<VehicleLocalPositionFactGroup*>(vehicle->localPositionFactGroup())) {
        double z = 0.0;
        double vx = 0.0;
        double vy = 0.0;
        double vz = 0.0;
        const bool haveX = finiteFact(local->x(), nullptr);
        const bool haveY = finiteFact(local->y(), nullptr);
        const bool haveZ = finiteFact(local->z(), &z);
        const bool haveVx = finiteFact(local->vx(), &vx);
        const bool haveVy = finiteFact(local->vy(), &vy);
        const bool haveVz = finiteFact(local->vz(), &vz);
        state.local_position_valid = haveX && haveY && haveZ;
        state.horizontal_velocity_valid = haveVx && haveVy;
        state.vertical_velocity_valid = haveVz;
        if (haveZ) {
            state.z = static_cast<float>(z);
        }
        if (haveVx) {
            state.vx = static_cast<float>(vx);
        }
        if (haveVy) {
            state.vy = static_cast<float>(vy);
        }
        if (haveVz) {
            state.vz = static_cast<float>(vz);
        }
    }

    state.armed = vehicle->armed();
    state.external_control_active = vehicle->guidedVelocityControlActive();

    const QString flightMode = vehicle->flightMode();
    state.return_home_valid = vehicle->coordinate().isValid() && vehicle->homePosition().isValid();
    state.return_home_active = !flightMode.isEmpty() &&
        (flightMode == vehicle->rtlFlightMode() ||
         (!vehicle->smartRTLFlightMode().isEmpty() && flightMode == vehicle->smartRTLFlightMode()));
    return state;
}

byn::FollowerCapabilities BynVehicleAdapter::capabilities() const
{
    const Vehicle* vehicle = _vehicle.data();
    byn::FollowerCapabilities capabilities;
    capabilities.position_hold = vehicle != nullptr;
    capabilities.velocity_yaw_rate = vehicle && vehicle->supportsGuidedVelocityControl();
    capabilities.hover = vehicle != nullptr;
    return capabilities;
}

void BynVehicleAdapter::set_detection_handler(DetectionHandler handler)
{
    _detectionHandler = std::move(handler);
}

bool BynVehicleAdapter::prepare()
{
    return _vehicle != nullptr && _vehicle->supportsGuidedVelocityControl();
}

bool BynVehicleAdapter::can_return_home() const
{
    return state().return_home_valid;
}

void BynVehicleAdapter::apply(const byn::FollowerAction& action)
{
    if (const auto* setpoint = std::get_if<byn::VelocityYawRateSetpoint>(&action)) {
        std::lock_guard<std::mutex> lock(_commandMutex);
        _lastVelocitySetpoint = *setpoint;
        _hasVelocitySetpoint = true;
        return;
    }

    if (const auto* request = std::get_if<byn::FlightRequest>(&action)) {
        Vehicle* vehicle = _vehicle.data();
        if (!vehicle) {
            return;
        }
        switch (*request) {
        case byn::FlightRequest::Arm:
            if (!vehicle->armed() && elapsedSince(_lastArmRequest, std::chrono::milliseconds(1000))) {
                _lastArmRequest = nowSteady();
                vehicle->setArmedShowError(true);
            }
            break;
        case byn::FlightRequest::EnableExternalControl:
            if (_catchActive && !vehicle->guidedVelocityControlActive() &&
                elapsedSince(_lastExternalControlRequest, std::chrono::milliseconds(500))) {
                _lastExternalControlRequest = nowSteady();
                vehicle->enterGuidedVelocityControl();
            }
            break;
        case byn::FlightRequest::PositionHeartbeat:
        case byn::FlightRequest::VelocityHeartbeat:
            break;
        case byn::FlightRequest::ReturnHome:
            if (!state().return_home_active &&
                elapsedSince(_lastReturnHomeRequest, std::chrono::milliseconds(1000))) {
                _lastReturnHomeRequest = nowSteady();
                vehicle->guidedModeRTL(false);
            }
            break;
        }
        return;
    }

    if (std::holds_alternative<byn::PositionSetpoint>(action)) {
        // PNG catch uses velocity/yaw-rate setpoints only.
    }
}

void BynVehicleAdapter::publish_telemetry(const byn::GuidanceTelemetry& /*telemetry*/)
{
}

byn::StatisticsResult BynVehicleAdapter::record(const byn::GuidanceTelemetry& /*telemetry*/)
{
    return {};
}

byn::VelocityYawRateSetpoint BynVehicleAdapter::latestVelocitySetpoint() const
{
    std::lock_guard<std::mutex> lock(_commandMutex);
    return _lastVelocitySetpoint;
}

bool BynVehicleAdapter::hasVelocitySetpoint() const
{
    std::lock_guard<std::mutex> lock(_commandMutex);
    return _hasVelocitySetpoint;
}

void BynVehicleAdapter::clearVelocitySetpoint()
{
    std::lock_guard<std::mutex> lock(_commandMutex);
    _lastVelocitySetpoint = {};
    _hasVelocitySetpoint = false;
}

void BynVehicleAdapter::resetCommandState()
{
    {
        std::lock_guard<std::mutex> lock(_commandMutex);
        _lastVelocitySetpoint = {};
        _hasVelocitySetpoint = false;
    }
    _lastArmRequest = {};
    _lastExternalControlRequest = {};
    _lastReturnHomeRequest = {};
}

void BynVehicleAdapter::enterGuidedVelocityControl()
{
    if (_vehicle) {
        _vehicle->enterGuidedVelocityControl();
    }
}

bool BynVehicleAdapter::isGuidedVelocityControlActive() const
{
    return _vehicle && _vehicle->guidedVelocityControlActive();
}

void BynVehicleAdapter::leaveGuidedVelocityControl()
{
    if (_vehicle) {
        _vehicle->leaveGuidedVelocityControl();
    }
}

void BynVehicleAdapter::sendGuidedVelocityYawRate(float vx, float vy, float vz, float yawRate) const
{
    if (_vehicle) {
        _vehicle->sendGuidedVelocityYawRate(vx, vy, vz, yawRate);
    }
}
