#pragma once

#include "byn/guidance_types.hpp"

#include <chrono>
#include <memory>
#include <mutex>
#include <optional>

#include <QtCore/QObject>
#include <QtCore/QVariantMap>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtPositioning/QGeoCoordinate>
#include <QtQmlIntegration/QtQmlIntegration>

#ifdef QGC_BYN_CSV_LOG
#include <byn/csv_writer.hpp>
#endif

class BynVehicleAdapter;
class Vehicle;

namespace byn {
class VisionPngFollower;
}

class BynCatchController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QObject* activeVehicle READ activeVehicle WRITE setActiveVehicle NOTIFY activeVehicleChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool positionSearch READ positionSearch WRITE setPositionSearch NOTIFY positionSearchChanged)
    Q_PROPERTY(double radiusM READ radiusM WRITE setRadiusM NOTIFY radiusMChanged)
    Q_PROPERTY(int turns READ turns WRITE setTurns NOTIFY turnsChanged)
    Q_PROPERTY(double speedMps READ speedMps WRITE setSpeedMps NOTIFY speedMpsChanged)
    Q_PROPERTY(int failsafeTimeoutMin READ failsafeTimeoutMin WRITE setFailsafeTimeoutMin NOTIFY failsafeTimeoutMinChanged)
    Q_PROPERTY(double turnsCompleted READ turnsCompleted NOTIFY turnsCompletedChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString stateName READ stateName NOTIFY stateNameChanged)
    Q_PROPERTY(bool caught READ caught NOTIFY caughtChanged)

public:
    explicit BynCatchController(QObject* parent = nullptr);
    ~BynCatchController() override;

    QObject* activeVehicle() const { return _activeVehicle; }
    void setActiveVehicle(QObject* vehicle);

    bool running() const { return _running; }
    bool positionSearch() const { return _positionSearch; }
    void setPositionSearch(bool positionSearch);
    double radiusM() const { return _radiusM; }
    void setRadiusM(double radiusM);
    int turns() const { return _turns; }
    void setTurns(int turns);
    double speedMps() const { return _speedMps; }
    void setSpeedMps(double speedMps);
    int failsafeTimeoutMin() const { return _failsafeTimeoutMin; }
    void setFailsafeTimeoutMin(int minutes);
    double turnsCompleted() const { return _turnsCompleted; }
    QString statusText() const { return _statusText; }
    QString stateName() const;
    bool caught() const { return _caught; }

    Q_INVOKABLE bool canActivate() const;
    Q_INVOKABLE bool start();
    Q_INVOKABLE void cancel();

signals:
    void activeVehicleChanged();
    void runningChanged();
    void positionSearchChanged();
    void radiusMChanged();
    void turnsChanged();
    void speedMpsChanged();
    void failsafeTimeoutMinChanged();
    void turnsCompletedChanged();
    void statusTextChanged();
    void stateNameChanged();
    void caughtChanged();

private slots:
    void _onVehicleCoordinateChanged();
    void _onVehicleMavCommandResult(int vehicleId, int component, int command, int result, int failureCode);
    void _onVehicleFlyingChanged();
    void _onVehicleFlightModeChanged(const QString& flightMode);
    void _onFailsafeTimeout();
    void _onStatusTrackingChanged();
    void _onStatusTrackingObservation(quint64 sequence, const QVariantMap& box,
                                      bool lost, qint64 stampNs);
    void _onStatusTrackingInitFailed(const QString& reason);
    void _onControlTick();
    void _onGuidanceTick();
    void _onStreamTick();
    void _onCapturePoll();

private:
    enum class State {
        Idle,
        OrbitSearch,
        PositionSearch,
        CatchHandoff,
        CatchTracking,
        Coast,
        HoverLost,
        Caught,
        Stop
    };

    enum class StopKind {
        None,
        Hold,
        Rtl
    };

    struct SeedVelocity {
        float vx = 0.0f;
        float vy = 0.0f;
        float vz = 0.0f;
    };

    void _resetProgress();
    void _cleanup(bool stopFailsafe = true);
    void _setStatus(const QString& text);
    void _setState(State state);
    void _handleProgress(const QGeoCoordinate& coord);
    void _finishAndRtl(const QString& reason);
    void _beginCatchHandoff();
    void _handleHandoffTick();
    void _handleTrackingTick();
    void _handleCaught(const QString& bodyName, double simTimeSec);
    void _handleStopTick();
    void _beginStopTransition(bool rtl, const QString& reason);
    void _requestHoldMode(Vehicle* vehicle);
    void _requestPositionMode(Vehicle* vehicle);
    void _requestRtlMode(Vehicle* vehicle);
    void _streamVelocitySetpoint();
#ifdef QGC_BYN_CSV_LOG
    void _ensureCsvLog();
    void _logCsvRow(float sentVx, float sentVy, float sentVz, float sentYawRate, double blend);
    void _stopCsvLog(const char* reason);
#endif
    bool _consumeObservation();
    void _clearCatchObjects();
    void _clearMailbox();
    bool _vehicleGuidedVelocityActive() const;
    bool _isOffboardMode(const QString& mode) const;
    static double _normalizeDeltaDeg(double delta);

    QGeoCoordinate _vehicleCoordinate() const;
    Vehicle* _vehicle() const;
    bool _vehicleFlying() const;
    double _vehicleAltitudeAmsl() const;
    QGeoCoordinate _vehicleHomePosition() const;
    bool _vehicleSupportsSmartRtl() const;
    bool _vehicleSupportsGuidedVelocityControl() const;
    bool _callVehicleGuidedOrbit(const QGeoCoordinate& center, double radius, double amslAlt, double turns, double velocityMps);

    QPointer<QObject> _activeVehicle;
    bool _running = false;
    bool _positionSearch = true;
    double _radiusM = 200.0;
    int _turns = 1;
    double _speedMps = 1.0;
    int _failsafeTimeoutMin = 10;
    double _turnsCompleted = 0.0;
    QString _statusText;

    QGeoCoordinate _centerCoord;
    double _lastBearingDeg = qQNaN();
    double _accumulatedDeg = 0.0;
    bool _turnTracking = false;
    bool _rtlSent = false;
    QTimer _failsafeTimer;
    QTimer _controlTimer;
    QTimer _guidanceTimer;
    QTimer _streamTimer;
    QTimer _captureTimer;

    State _state = State::Idle;
    BynVehicleAdapter* _adapter = nullptr;
    std::unique_ptr<byn::VisionPngFollower> _vision;
    std::mutex _mailboxMutex;
    std::optional<byn::DetectionObservation> _mailbox;

    bool _caught = false;
    QString _captureFilePath;
    qint64 _captureFileLastMtimeMs = -1;
    qint64 _captureFileLastSize = -1;

    bool _streamingActive = false;
    bool _hasValidObservation = false;
    bool _latestObservationLost = false;
    bool _offboardRequested = false;
    bool _offboardConfirmed = false;
    std::chrono::steady_clock::time_point _handoffStartedAt{};
    std::chrono::steady_clock::time_point _offboardRequestedAt{};
    std::chrono::steady_clock::time_point _offboardDeadline{};
    std::chrono::steady_clock::time_point _catchTrackingStartedAt{};
    std::chrono::steady_clock::time_point _lastValidObservationAt{};
    std::chrono::steady_clock::time_point _coastReferenceAt{};
    std::chrono::steady_clock::time_point _coastEnteredAt{};
    std::chrono::steady_clock::time_point _blendStartedAt{};
    SeedVelocity _seedVelocity{};

    double _visionCoastTimeoutSeconds = 0.10;
    double _visionDetectionTimeoutSeconds = 0.20;

    StopKind _stopKind = StopKind::None;
    std::chrono::steady_clock::time_point _stopRequestedAt{};
    std::chrono::steady_clock::time_point _stopLastRetryAt{};

#ifdef ROM_DEBUG
    std::chrono::steady_clock::time_point _debugFreqWindowStart{};
    std::chrono::steady_clock::time_point _debugLastStreamAt{};
    int _debugStreamSends = 0;
    int _debugGuidanceTicks = 0;
    int _debugControlTicks = 0;
    double _debugIntervalSumMs = 0.0;
    double _debugIntervalMinMs = 0.0;
    double _debugIntervalMaxMs = 0.0;
#endif

#ifdef QGC_BYN_CSV_LOG
    std::unique_ptr<byn::CsvWriter> _csvWriter;
    QString _csvPath;
    bool _csvOpen = false;
    qint64 _csvRows = 0;
    std::chrono::steady_clock::time_point _csvStartTime{};
    quint64 _csvFrameSequence = 0;
    std::chrono::steady_clock::time_point _csvObsReceivedAt{};
    bool _csvObsFound = false;
    bool _csvObsLost = true;
    int _csvObsX = 0;
    int _csvObsY = 0;
    int _csvObsW = 0;
    int _csvObsH = 0;
    int _csvImageW = 0;
    int _csvImageH = 0;
    double _csvConfidence = 0.0;
    float _csvLastSentVx = 0.0f;
    float _csvLastSentVy = 0.0f;
    float _csvLastSentVz = 0.0f;
    float _csvLastSentYawRate = 0.0f;
    double _csvLastBlend = 1.0;
#endif
};
