#pragma once

#include <memory>

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtCore/QVariantList>
#include <QtGui/QImage>
#include <QtMultimedia/QVideoFrame>
#include <QtMultimedia/QVideoSink>
#include <QtQmlIntegration/QtQmlIntegration>

namespace byn_drone_detector {
class DroneDetector;
}

class BynDroneDetectorWorker : public QObject
{
    Q_OBJECT

public:
    explicit BynDroneDetectorWorker(QObject* parent = nullptr);
    ~BynDroneDetectorWorker() override;

public slots:
    void processFrame(quint64 sequence, const QImage& image);

signals:
    void detectionsReady(quint64 sequence, const QVariantList& detections);

private:
    bool _ensureDetector();

    std::unique_ptr<byn_drone_detector::DroneDetector> _detector;
    bool _initFailed = false;
};

class BynDroneDetector : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QObject* videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    Q_PROPERTY(QVariantList detections READ detections NOTIFY detectionsChanged)

public:
    explicit BynDroneDetector(QObject* parent = nullptr);
    ~BynDroneDetector() override;

    bool active() const { return _active; }
    void setActive(bool active);
    QObject* videoSink() const { return _videoSink.data(); }
    void setVideoSink(QObject* videoSink);
    QVariantList detections() const { return _detections; }

signals:
    void activeChanged();
    void videoSinkChanged();
    void detectionsChanged();
    void _frameReady(quint64 sequence, const QImage& image);

private slots:
    void _onVideoFrameChanged(const QVideoFrame& frame);
    void _onDetectionsReady(quint64 sequence, const QVariantList& detections);

private:
    void _ensureWorker();

    QPointer<QVideoSink> _videoSink;
    QMetaObject::Connection _videoFrameConnection;
    bool _active = false;
    bool _inFlight = false;
    quint64 _frameSequence = 0;

    QVariantList _detections;
    QThread* _workerThread = nullptr;
    BynDroneDetectorWorker* _worker = nullptr;
};
