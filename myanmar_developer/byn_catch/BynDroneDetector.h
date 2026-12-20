#pragma once

#include <memory>

#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>
#include <QtGui/QImage>
#include <QtMultimedia/QVideoFrame>
#include <QtMultimedia/QVideoSink>
#include <QtQmlIntegration/QtQmlIntegration>

namespace byn_drone_detector {
class DroneDetector;
class LightTracker;
}

class BynDroneDetectorWorker : public QObject
{
    Q_OBJECT

public:
    explicit BynDroneDetectorWorker(QObject* parent = nullptr);
    ~BynDroneDetectorWorker() override;

public slots:
    void processFrame(quint64 sequence, const QImage& image);
    void startTracking(quint64 sequence, double x, double y, double width, double height);
    void stopTracking();

signals:
    void detectionsReady(quint64 sequence, const QVariantList& detections);
    void frameDone(quint64 sequence);
    void trackingStarted(quint64 sequence);
    void trackingInitFailed(const QString& reason);
    void trackingUpdated(quint64 sequence, const QVariantMap& box, bool lost, qint64 stampNs);

private:
    void _processImage(quint64 sequence, const QImage& image);
    bool _ensureDetector();
    bool _ensureTracker();
    QVariantMap _trackedBoxMap(const QImage& image, int x, int y, int width, int height,
                               float confidence, bool lost) const;
    void _rememberFrame(quint64 sequence, const QImage& image);
    QImage _frameForSequence(quint64 sequence) const;
    void _resetTrackValidation();

    std::unique_ptr<byn_drone_detector::DroneDetector> _detector;
    std::unique_ptr<byn_drone_detector::LightTracker> _tracker;
    bool _initFailed = false;
    bool _trackerFailed = false;

    // Bounded recent-frame cache so click-to-track always initializes from the
    // exact frame whose detections were displayed.
    QHash<quint64, QImage> _recentFrames;
    QList<quint64> _recentFrameOrder;
    static constexpr int kMaxRecentFrames = 12;

    bool _tracking = false;
    bool _hasLastTrackedBox = false;
    double _lastTrackedCenterX = 0.0;
    double _lastTrackedCenterY = 0.0;
    int _lastTrackedWidth = 0;
    int _lastTrackedHeight = 0;
};

class BynDroneDetector : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QObject* videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    Q_PROPERTY(QVariantList detections READ detections NOTIFY detectionsChanged)
    Q_PROPERTY(quint64 frameSequence READ frameSequence NOTIFY frameSequenceChanged)
    Q_PROPERTY(int frameWidth READ frameWidth NOTIFY frameSizeChanged)
    Q_PROPERTY(int frameHeight READ frameHeight NOTIFY frameSizeChanged)
    Q_PROPERTY(bool tracking READ tracking NOTIFY trackingChanged)
    Q_PROPERTY(QVariantMap trackedBox READ trackedBox NOTIFY trackedBoxChanged)
    Q_PROPERTY(bool trackingLost READ trackingLost NOTIFY trackingLostChanged)

public:
    explicit BynDroneDetector(QObject* parent = nullptr);
    ~BynDroneDetector() override;

    bool active() const { return _active; }
    void setActive(bool active);
    QObject* videoSink() const { return _videoSink.data(); }
    void setVideoSink(QObject* videoSink);
    QVariantList detections() const { return _detections; }
    quint64 frameSequence() const { return _detectionsSequence; }
    int frameWidth() const { return _imageWidth; }
    int frameHeight() const { return _imageHeight; }
    bool tracking() const { return _tracking; }
    QVariantMap trackedBox() const { return _trackedBox; }
    bool trackingLost() const { return _trackingLost; }

    // Start/stop the LightTrack tracker on the exact frame identified by
    // `sequence`. The box is normalized (0..1) in image coordinates.
    Q_INVOKABLE void startTracking(quint64 sequence, double x, double y, double width, double height);
    Q_INVOKABLE void stopTracking();

signals:
    void activeChanged();
    void videoSinkChanged();
    void detectionsChanged();
    void frameSequenceChanged();
    void frameSizeChanged();
    void trackingChanged();
    void trackedBoxChanged();
    void trackingLostChanged();
    void trackingStarted();
    void trackingUpdated(quint64 sequence, const QVariantMap& box, bool lost, qint64 stampNs);
    void trackingInitFailed(const QString& reason);

    void _frameReady(quint64 sequence, const QImage& image);
    void _startTrackingRequested(quint64 sequence, double x, double y, double width, double height);
    void _stopTrackingRequested();

private slots:
    void _onVideoFrameChanged(const QVideoFrame& frame);
    void _onDetectionsReady(quint64 sequence, const QVariantList& detections);
    void _onFrameDone(quint64 sequence);
    void _onTrackingStarted(quint64 sequence);
    void _onTrackingInitFailed(const QString& reason);
    void _onTrackingUpdated(quint64 sequence, const QVariantMap& box, bool lost, qint64 stampNs);

private:
    void _ensureWorker();
    void _clearTrackingState();

    QPointer<QVideoSink> _videoSink;
    QMetaObject::Connection _videoFrameConnection;
    bool _active = false;
    bool _inFlight = false;
    quint64 _frameSequence = 0;
    quint64 _submittedSequence = 0;
    int _imageWidth = 0;
    int _imageHeight = 0;

    QVariantList _detections;
    quint64 _detectionsSequence = 0;

    bool _tracking = false;
    bool _trackingLost = false;
    QVariantMap _trackedBox;

    QThread* _workerThread = nullptr;
    BynDroneDetectorWorker* _worker = nullptr;
};
