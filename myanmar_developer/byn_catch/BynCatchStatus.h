#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>
#include <QtQmlIntegration/QtQmlIntegration>

class QJSEngine;
class QQmlEngine;
class BynDroneDetector;

// Shared state and vision hub for BYN Catch. Implemented as a QML singleton so
// the toolbar controller and every video-view overlay agree on the active
// detector, click-selected tracker, and running state.
class BynCatchStatus : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(QVariantList detections READ detections NOTIFY detectionsChanged)
    Q_PROPERTY(quint64 frameSequence READ frameSequence NOTIFY frameSequenceChanged)
    Q_PROPERTY(int frameWidth READ frameWidth NOTIFY frameSizeChanged)
    Q_PROPERTY(int frameHeight READ frameHeight NOTIFY frameSizeChanged)
    Q_PROPERTY(bool tracking READ tracking NOTIFY trackingChanged)
    Q_PROPERTY(QVariantMap trackedBox READ trackedBox NOTIFY trackedBoxChanged)
    Q_PROPERTY(bool trackingLost READ trackingLost NOTIFY trackingLostChanged)
    Q_PROPERTY(bool caught READ caught NOTIFY caughtChanged)

public:
    static BynCatchStatus* instance();
    static BynCatchStatus* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    bool running() const { return _running; }
    void setRunning(bool running);

    bool caught() const { return _caught; }
    void setCaught(bool caught);

    QVariantList detections() const;
    quint64 frameSequence() const;
    int frameWidth() const;
    int frameHeight() const;
    bool tracking() const;
    QVariantMap trackedBox() const;
    bool trackingLost() const;

    // Bind the detector to the active video sink. `owner` identifies the QML
    // overlay so one view cannot clear a sink that another view just set.
    Q_INVOKABLE void setVideoSink(QObject* videoSink, QObject* owner = nullptr);

    // Human clicked a detected green box. The tracker is initialized from the
    // exact frame/box snapshot and immediately begins emitting observations.
    Q_INVOKABLE bool beginTracking(qint64 sequence, double x, double y,
                                   double width, double height);
    Q_INVOKABLE void cancelTracking();

signals:
    void runningChanged();
    void detectionsChanged();
    void frameSequenceChanged();
    void frameSizeChanged();
    void trackingChanged();
    void trackedBoxChanged();
    void trackingLostChanged();
    void caughtChanged();

    void trackingStarted();
    void trackingStopped();
    void trackingInitFailed(const QString& reason);
    void trackingObservation(quint64 sequence, const QVariantMap& box,
                             bool lost, qint64 stampNs);

private slots:
    void _onDetectorTrackingChanged();
    void _onDetectorTrackingUpdated(quint64 sequence, const QVariantMap& box,
                                    bool lost, qint64 stampNs);
    void _onDetectorTrackingInitFailed(const QString& reason);

private:
    // Private so Qt's QML_SINGLETON factory (create()) is used instead of
    // constructing a second QML-only instance.
    explicit BynCatchStatus(QObject* parent = nullptr);

    BynDroneDetector* _detector = nullptr;
    QPointer<QObject> _videoSinkOwner;
    bool _running = false;
    bool _tracking = false;
    bool _caught = false;
};
