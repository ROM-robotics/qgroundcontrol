#pragma once

#include "byn/follower.hpp"

#include <chrono>
#include <mutex>

#include <QtCore/QPointer>

class Vehicle;

// Adapter connecting the ROS-free byn_drone_follower guidance/follower contract
// to a QGroundControl Vehicle. State is read from the live vehicle facts and
// velocity/yaw-rate setpoints are sent through the firmware plugin abstraction.
class BynVehicleAdapter final : public byn::Follower
{
public:
    explicit BynVehicleAdapter(Vehicle* vehicle);
    ~BynVehicleAdapter() override = default;

    void setVehicle(Vehicle* vehicle);
    void setCatchActive(bool active);

    byn::FollowerState state() const override;
    byn::FollowerCapabilities capabilities() const override;
    void set_detection_handler(DetectionHandler handler) override;
    bool prepare() override;
    bool can_return_home() const override;
    void apply(const byn::FollowerAction& action) override;
    void publish_telemetry(const byn::GuidanceTelemetry& telemetry) override;
    byn::StatisticsResult record(const byn::GuidanceTelemetry& telemetry) override;

    // Latest setpoint computed by the guidance control tick.
    byn::VelocityYawRateSetpoint latestVelocitySetpoint() const;
    bool hasVelocitySetpoint() const;
    void clearVelocitySetpoint();
    void resetCommandState();

    void enterGuidedVelocityControl();
    bool isGuidedVelocityControlActive() const;
    void leaveGuidedVelocityControl();
    void sendGuidedVelocityYawRate(float vx, float vy, float vz, float yawRate) const;

private:
    QPointer<Vehicle> _vehicle;
    bool _catchActive = false;
    DetectionHandler _detectionHandler;
    mutable std::mutex _commandMutex;
    byn::VelocityYawRateSetpoint _lastVelocitySetpoint{};
    bool _hasVelocitySetpoint = false;
    byn::TimePoint _lastArmRequest{};
    byn::TimePoint _lastExternalControlRequest{};
    byn::TimePoint _lastReturnHomeRequest{};
};
