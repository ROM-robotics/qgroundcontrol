#include "BynDroneDetector.h"

#include <algorithm>
#include <exception>

#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QMetaObject>
#include <QtCore/QVariantMap>

#include <opencv2/core.hpp>

#include "byn_drone_detector/drone_detector.h"

namespace {

QString resolveModelPath()
{
    const QString envPath = qEnvironmentVariable("BYN_DRONE_DETECTOR_MODEL_PATH");
    if (!envPath.isEmpty() && QFileInfo::exists(envPath)) {
        return envPath;
    }

#ifdef BYN_DRONE_DETECTOR_DEFAULT_MODEL_PATH
    const QString defaultPath = QStringLiteral(BYN_DRONE_DETECTOR_DEFAULT_MODEL_PATH);
    if (QFileInfo::exists(defaultPath)) {
        return defaultPath;
    }
#endif

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/byn_drone_detector/model/yolov5/drone_v1200.onnx"),
        appDir + QStringLiteral("/../byn_drone_detector/model/yolov5/drone_v1200.onnx"),
        appDir + QStringLiteral("/model/yolov5/drone_v1200.onnx"),
        QDir::currentPath() + QStringLiteral("/byn_drone_detector/model/yolov5/drone_v1200.onnx"),
        QDir::currentPath() + QStringLiteral("/myanmar_developer/byn_drone_detector/model/yolov5/drone_v1200.onnx"),
        QDir::currentPath() + QStringLiteral("/model/yolov5/drone_v1200.onnx")
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }

    return QString();
}

} // namespace

BynDroneDetectorWorker::BynDroneDetectorWorker(QObject* parent)
    : QObject(parent)
{
}

BynDroneDetectorWorker::~BynDroneDetectorWorker() = default;

bool BynDroneDetectorWorker::_ensureDetector()
{
    if (_detector) {
        return true;
    }
    if (_initFailed) {
        return false;
    }

    const QString modelPath = resolveModelPath();
    if (modelPath.isEmpty()) {
        qWarning() << "BynDroneDetector: detector model file not found";
        _initFailed = true;
        return false;
    }

    try {
        byn_drone_detector::DroneDetectorConfig config;
        config.model_path = modelPath.toStdString();
        config.conf_threshold = 0.4f;
        config.iou_threshold = 0.45f;
        config.input_width = 640;
        config.input_height = 640;

        _detector = std::make_unique<byn_drone_detector::DroneDetector>(config);
        qInfo() << "BynDroneDetector: loaded detector model" << modelPath;
    } catch (const std::exception& error) {
        qWarning() << "BynDroneDetector: failed to load detector model" << modelPath << error.what();
        _initFailed = true;
        return false;
    } catch (...) {
        qWarning() << "BynDroneDetector: failed to load detector model" << modelPath;
        _initFailed = true;
        return false;
    }

    return true;
}

void BynDroneDetectorWorker::processFrame(quint64 sequence, const QImage& image)
{
    QVariantList results;

    if (image.isNull() || !_ensureDetector()) {
        emit detectionsReady(sequence, results);
        return;
    }

    try {
        const QImage bgrImage = image.convertToFormat(QImage::Format_BGR888);
        if (bgrImage.isNull()) {
            emit detectionsReady(sequence, results);
            return;
        }

        const cv::Mat bgr(bgrImage.height(), bgrImage.width(), CV_8UC3,
                          const_cast<uchar*>(bgrImage.constBits()),
                          static_cast<size_t>(bgrImage.bytesPerLine()));
        const std::vector<byn_drone_detector::Detection> detections = _detector->detect(bgr);

        const int imageWidth = bgr.cols;
        const int imageHeight = bgr.rows;
        if (imageWidth > 0 && imageHeight > 0) {
            results.reserve(static_cast<qsizetype>(detections.size()));
            for (const byn_drone_detector::Detection& detection : detections) {
                if (detection.box.width <= 0 || detection.box.height <= 0) {
                    continue;
                }

                const int x0 = std::max(0, detection.box.x);
                const int y0 = std::max(0, detection.box.y);
                const int x1 = std::min(imageWidth, detection.box.x + detection.box.width);
                const int y1 = std::min(imageHeight, detection.box.y + detection.box.height);
                if (x1 <= x0 || y1 <= y0) {
                    continue;
                }

                QVariantMap box;
                box.insert(QStringLiteral("x"), static_cast<double>(x0) / imageWidth);
                box.insert(QStringLiteral("y"), static_cast<double>(y0) / imageHeight);
                box.insert(QStringLiteral("width"), static_cast<double>(x1 - x0) / imageWidth);
                box.insert(QStringLiteral("height"), static_cast<double>(y1 - y0) / imageHeight);
                box.insert(QStringLiteral("confidence"), detection.conf);
                box.insert(QStringLiteral("classId"), detection.class_id);
                results.append(box);
            }
        }
    } catch (const std::exception& error) {
        qWarning() << "BynDroneDetector: detection failed" << error.what();
    } catch (...) {
        qWarning() << "BynDroneDetector: detection failed";
    }

    emit detectionsReady(sequence, results);
}

BynDroneDetector::BynDroneDetector(QObject* parent)
    : QObject(parent)
{
}

BynDroneDetector::~BynDroneDetector()
{
    if (_videoSink) {
        disconnect(_videoFrameConnection);
    }
    if (_workerThread) {
        _workerThread->quit();
        _workerThread->wait();
        delete _worker;
        _worker = nullptr;
        delete _workerThread;
        _workerThread = nullptr;
    }
}

void BynDroneDetector::setActive(bool active)
{
    if (_active == active) {
        return;
    }

    _active = active;
    if (!_active) {
        ++_frameSequence;
        _inFlight = false;
        if (!_detections.isEmpty()) {
            _detections.clear();
            emit detectionsChanged();
        }
    } else if (_videoSink) {
        _ensureWorker();
    }

    emit activeChanged();
}

void BynDroneDetector::setVideoSink(QObject* videoSinkObject)
{
    QVideoSink* videoSink = qobject_cast<QVideoSink*>(videoSinkObject);
    if (_videoSink == videoSink) {
        return;
    }

    if (_videoSink) {
        disconnect(_videoFrameConnection);
    }

    _videoSink = videoSink;
    if (_videoSink) {
        _videoFrameConnection = connect(_videoSink, &QVideoSink::videoFrameChanged,
                                         this, &BynDroneDetector::_onVideoFrameChanged);
    }

    if (!_detections.isEmpty()) {
        _detections.clear();
        emit detectionsChanged();
    }

    emit videoSinkChanged();

    if (_active && _videoSink) {
        _ensureWorker();
    }
}

void BynDroneDetector::_ensureWorker()
{
    if (_workerThread) {
        return;
    }

    _workerThread = new QThread(this);
    _workerThread->setObjectName(QStringLiteral("BynDroneDetector"));
    _worker = new BynDroneDetectorWorker();
    _worker->moveToThread(_workerThread);

    connect(this, &BynDroneDetector::_frameReady, _worker, &BynDroneDetectorWorker::processFrame, Qt::QueuedConnection);
    connect(_worker, &BynDroneDetectorWorker::detectionsReady, this, &BynDroneDetector::_onDetectionsReady, Qt::QueuedConnection);

    _workerThread->start();
}

void BynDroneDetector::_onVideoFrameChanged(const QVideoFrame& frame)
{
    if (!_active || _inFlight || !_worker || !frame.isValid()) {
        return;
    }

    const QImage image = frame.toImage();
    if (image.isNull()) {
        return;
    }

    _inFlight = true;
    emit _frameReady(++_frameSequence, image);
}

void BynDroneDetector::_onDetectionsReady(quint64 sequence, const QVariantList& detections)
{
    if (!_active || sequence != _frameSequence) {
        return;
    }

    _inFlight = false;

    if (_detections == detections) {
        return;
    }

    _detections = detections;
    emit detectionsChanged();
}
