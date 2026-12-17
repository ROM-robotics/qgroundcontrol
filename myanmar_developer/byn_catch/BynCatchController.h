#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtPositioning/QGeoCoordinate>
#include <QtQmlIntegration/QtQmlIntegration>

class BynCatchController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QObject* activeVehicle READ activeVehicle WRITE setActiveVehicle NOTIFY activeVehicleChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(double radiusM READ radiusM WRITE setRadiusM NOTIFY radiusMChanged)
    Q_PROPERTY(int turns READ turns WRITE setTurns NOTIFY turnsChanged)
    Q_PROPERTY(double speedMps READ speedMps WRITE setSpeedMps NOTIFY speedMpsChanged)
    Q_PROPERTY(int failsafeTimeoutMin READ failsafeTimeoutMin WRITE setFailsafeTimeoutMin NOTIFY failsafeTimeoutMinChanged)
    Q_PROPERTY(double turnsCompleted READ turnsCompleted NOTIFY turnsCompletedChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)

public:
    explicit BynCatchController(QObject* parent = nullptr);

    QObject* activeVehicle() const { return _activeVehicle; }
    void setActiveVehicle(QObject* vehicle);

    bool running() const { return _running; }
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

    Q_INVOKABLE bool canActivate() const;
    Q_INVOKABLE bool start();
    Q_INVOKABLE void cancel();

signals:
    void activeVehicleChanged();
    void runningChanged();
    void radiusMChanged();
    void turnsChanged();
    void speedMpsChanged();
    void failsafeTimeoutMinChanged();
    void turnsCompletedChanged();
    void statusTextChanged();

private slots:
    void _onVehicleCoordinateChanged();
    void _onVehicleMavCommandResult(int vehicleId, int component, int command, int result, int failureCode);
    void _onVehicleFlyingChanged();
    void _onFailsafeTimeout();

private:
    void _resetProgress();
    void _cleanup(bool stopFailsafe = true);
    void _setStatus(const QString& text);
    void _handleProgress(const QGeoCoordinate& coord);
    void _finishAndRtl(const QString& reason);
    static double _normalizeDeltaDeg(double delta);

    QGeoCoordinate _vehicleCoordinate() const;
    bool _vehicleFlying() const;
    double _vehicleAltitudeAmsl() const;
    QGeoCoordinate _vehicleHomePosition() const;
    bool _vehicleSupportsSmartRtl() const;
    bool _callVehicleGuidedOrbit(const QGeoCoordinate& center, double radius, double amslAlt, double turns, double velocityMps);
    bool _callVehicleGuidedRtl();

    QPointer<QObject> _activeVehicle;
    bool _running = false;
    double _radiusM = 200.0;
    int _turns = 1;
    double _speedMps = 1.0;
    int _failsafeTimeoutMin = 10;
    double _turnsCompleted = 0.0;
    QString _statusText;

    QGeoCoordinate _centerCoord;
    double _lastBearingDeg = qQNaN();
    double _accumulatedDeg = 0.0;
    bool _tracking = false;
    bool _rtlSent = false;
    QTimer _failsafeTimer;
};
