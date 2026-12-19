#include "BynDroneDetector.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>

#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QMetaObject>
#include <QtCore/QString>
#include <QtCore/QVariantMap>

#include <opencv2/core.hpp>

#include "byn_drone_detector/drone_detector.h"
#include "byn_drone_detector/light_tracker.h"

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
        // appDir + QStringLiteral("/byn_drone_detector/model/yolov5/drone_v1200.onnx"),
        // appDir + QStringLiteral("/../byn_drone_detector/model/yolov5/drone_v1200.onnx"),
        // appDir + QStringLiteral("/model/yolov5/drone_v1200.onnx"),
        // QDir::currentPath() + QStringLiteral("/byn_drone_detector/model/yolov5/drone_v1200.onnx"),
        // QDir::currentPath() + QStringLiteral("/myanmar_developer/byn_drone_detector/model/yolov5/drone_v1200.onnx"),
        // QDir::currentPath() + QStringLiteral("/model/yolov5/drone_v1200.onnx")
        appDir + QStringLiteral("/byn_drone_detector/model/yolov5/mujoco_drone.onnx"),
        appDir + QStringLiteral("/../byn_drone_detector/model/yolov5/mujoco_drone.onnx"),
        appDir + QStringLiteral("/model/yolov5/mujoco_drone.onnx"),
        QDir::currentPath() + QStringLiteral("/byn_drone_detector/model/yolov5/mujoco_drone.onnx"),
        QDir::currentPath() + QStringLiteral("/myanmar_developer/byn_drone_detector/model/yolov5/mujoco_drone.onnx"),
        QDir::currentPath() + QStringLiteral("/model/yolov5/mujoco_drone.onnx")
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }

    return QString();
}

QString resolveLightTrackerDir()
{
    const QString envDir = qEnvironmentVariable("BYN_LIGHT_TRACKER_MODEL_DIR");
    if (!envDir.isEmpty() && QFileInfo::exists(envDir + QStringLiteral("/lighttrack_init.onnx"))) {
        return envDir;
    }

#ifdef BYN_DRONE_DETECTOR_DEFAULT_LIGHTTRACK_DIR
    const QString defaultDir = QStringLiteral(BYN_DRONE_DETECTOR_DEFAULT_LIGHTTRACK_DIR);
    if (QFileInfo::exists(defaultDir + QStringLiteral("/lighttrack_init.onnx"))) {
        return defaultDir;
    }
#endif

    const QString detectorModel = resolveModelPath();
    if (!detectorModel.isEmpty()) {
        const QDir modelDir = QFileInfo(detectorModel).absoluteDir();
        const QString candidate = modelDir.filePath(QStringLiteral("../light_track"));
        if (QFileInfo::exists(candidate + QStringLiteral("/lighttrack_init.onnx"))) {
            return QDir::cleanPath(candidate);
        }
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir::cleanPath(appDir + QStringLiteral("/../byn_drone_detector/model/light_track")),
        QDir::cleanPath(appDir + QStringLiteral("/byn_drone_detector/model/light_track")),
        QDir::currentPath() + QStringLiteral("/byn_drone_detector/model/light_track"),
        QDir::currentPath() + QStringLiteral("/myanmar_developer/byn_drone_detector/model/light_track")
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo::exists(candidate + QStringLiteral("/lighttrack_init.onnx"))) {
            return candidate;
        }
    }
    return QString();
}

qint64 steadyNowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

BynDroneDetectorWorker::BynDroneDetectorWorker(QObject* parent)
    : QObject(parent)
{
}

BynDroneDetectorWorker::~BynDroneDetectorWorker() = default;

void BynDroneDetectorWorker::_rememberFrame(quint64 sequence, const QImage& image)
{
    if (image.isNull()) {
        return;
    }
    _recentFrames.insert(sequence, image);
    _recentFrameOrder.append(sequence);
    while (_recentFrameOrder.size() > kMaxRecentFrames) {
        const quint64 oldSequence = _recentFrameOrder.takeFirst();
        _recentFrames.remove(oldSequence);
    }
}

QImage BynDroneDetectorWorker::_frameForSequence(quint64 sequence) const
{
    return _recentFrames.value(sequence);
}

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

bool BynDroneDetectorWorker::_ensureTracker()
{
    if (_tracker) {
        return true;
    }
    if (_trackerFailed) {
        return false;
    }

    const QString modelDir = resolveLightTrackerDir();
    if (modelDir.isEmpty()) {
        qWarning() << "BynDroneDetector: LightTracker model files not found";
        _trackerFailed = true;
        return false;
    }

    try {
        const QString initBase = modelDir + QStringLiteral("/lighttrack_init");
        const QString updateBase = modelDir + QStringLiteral("/lighttrack_update");
        _tracker = std::make_unique<byn_drone_detector::LightTracker>(
            initBase.toStdString(), updateBase.toStdString());
        qInfo() << "BynDroneDetector: loaded LightTracker models" << modelDir;
    } catch (const std::exception& error) {
        qWarning() << "BynDroneDetector: failed to load LightTracker models" << modelDir << error.what();
        _trackerFailed = true;
        return false;
    } catch (...) {
        qWarning() << "BynDroneDetector: failed to load LightTracker models" << modelDir;
        _trackerFailed = true;
        return false;
    }

    return true;
}

QVariantMap BynDroneDetectorWorker::_trackedBoxMap(
    const QImage& image, int x, int y, int width, int height,
    float confidence, bool lost) const
{
    QVariantMap box;
    if (image.isNull() || image.width() <= 0 || image.height() <= 0) {
        return box;
    }

    const int x0 = std::clamp(x, 0, image.width());
    const int y0 = std::clamp(y, 0, image.height());
    const int x1 = std::clamp(x + width, 0, image.width());
    const int y1 = std::clamp(y + height, 0, image.height());
    if (x1 <= x0 || y1 <= y0) {
        return box;
    }

    box.insert(QStringLiteral("x"), static_cast<double>(x0) / image.width());
    box.insert(QStringLiteral("y"), static_cast<double>(y0) / image.height());
    box.insert(QStringLiteral("width"), static_cast<double>(x1 - x0) / image.width());
    box.insert(QStringLiteral("height"), static_cast<double>(y1 - y0) / image.height());
    box.insert(QStringLiteral("pixelX"), x0);
    box.insert(QStringLiteral("pixelY"), y0);
    box.insert(QStringLiteral("pixelWidth"), x1 - x0);
    box.insert(QStringLiteral("pixelHeight"), y1 - y0);
    box.insert(QStringLiteral("imageWidth"), image.width());
    box.insert(QStringLiteral("imageHeight"), image.height());
    box.insert(QStringLiteral("confidence"), confidence);
    box.insert(QStringLiteral("lost"), lost);
    return box;
}

void BynDroneDetectorWorker::processFrame(quint64 sequence, const QImage& image)
{
    if (!image.isNull()) {
        _rememberFrame(sequence, image);
    }

    const auto finishFrame = [this, sequence]() { emit frameDone(sequence); };
    const QImage bgrImage = image.convertToFormat(QImage::Format_BGR888);
    if (bgrImage.isNull()) {
        if (_tracking) {
            emit trackingUpdated(sequence, QVariantMap(), true, steadyNowNs());
        } else {
            emit detectionsReady(sequence, QVariantList());
        }
        finishFrame();
        return;
    }

    const cv::Mat bgr(bgrImage.height(), bgrImage.width(), CV_8UC3,
                      const_cast<uchar*>(bgrImage.constBits()),
                      static_cast<size_t>(bgrImage.bytesPerLine()));

    if (_tracking) {
        if (!_ensureTracker()) {
            _tracking = false;
            emit trackingInitFailed(QStringLiteral("LightTracker models unavailable"));
            finishFrame();
            return;
        }
        try {
            _tracker->track(bgr);
            const cv::Point pos = _tracker->target_pos();
            const cv::Point2f size = _tracker->target_size();
            const float score = _tracker->score();
            const bool lost = _tracker->lost() || !std::isfinite(score) || score <= 0.0f;

            const int w = std::max(1, static_cast<int>(std::lround(size.x)));
            const int h = std::max(1, static_cast<int>(std::lround(size.y)));
            const int x = static_cast<int>(std::lround(pos.x - w / 2.0));
            const int y = static_cast<int>(std::lround(pos.y - h / 2.0));
            const QVariantMap box = lost ? QVariantMap()
                                         : _trackedBoxMap(image, x, y, w, h, score, false);
            if (box.isEmpty()) {
                emit trackingUpdated(sequence, QVariantMap(), true, steadyNowNs());
            } else {
                emit trackingUpdated(sequence, box, false, steadyNowNs());
            }
        } catch (const std::exception& error) {
            qWarning() << "BynDroneDetector: tracking failed" << error.what();
            emit trackingUpdated(sequence, QVariantMap(), true, steadyNowNs());
        } catch (...) {
            qWarning() << "BynDroneDetector: tracking failed";
            emit trackingUpdated(sequence, QVariantMap(), true, steadyNowNs());
        }
        finishFrame();
        return;
    }

    QVariantList results;
    if (!_ensureDetector()) {
        emit detectionsReady(sequence, results);
        finishFrame();
        return;
    }

    try {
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
    finishFrame();
}

void BynDroneDetectorWorker::startTracking(
    quint64 sequence, double x, double y, double width, double height)
{
    if (!_ensureTracker()) {
        emit trackingInitFailed(QStringLiteral("LightTracker models unavailable"));
        return;
    }
    if (!std::isfinite(x) || !std::isfinite(y) ||
        !std::isfinite(width) || !std::isfinite(height) ||
        !(width > 0.0) || !(height > 0.0)) {
        emit trackingInitFailed(QStringLiteral("Invalid tracking box"));
        return;
    }

    const QImage frame = _frameForSequence(sequence);
    if (frame.isNull() || frame.width() <= 0 || frame.height() <= 0) {
        emit trackingInitFailed(QStringLiteral("Clicked frame is no longer available"));
        return;
    }

    const QImage bgrImage = frame.convertToFormat(QImage::Format_BGR888);
    if (bgrImage.isNull()) {
        emit trackingInitFailed(QStringLiteral("Invalid tracking frame"));
        return;
    }
    const cv::Mat bgr(bgrImage.height(), bgrImage.width(), CV_8UC3,
                      const_cast<uchar*>(bgrImage.constBits()),
                      static_cast<size_t>(bgrImage.bytesPerLine()));

    const int imgW = bgr.cols;
    const int imgH = bgr.rows;
    if (imgW <= 0 || imgH <= 0) {
        emit trackingInitFailed(QStringLiteral("Invalid tracking frame size"));
        return;
    }
    if (x >= 1.0 || y >= 1.0 || x + width <= 0.0 || y + height <= 0.0) {
        emit trackingInitFailed(QStringLiteral("Tracking box outside frame"));
        return;
    }

    const int x0 = std::clamp(static_cast<int>(std::lround(x * imgW)), 0, imgW - 1);
    const int y0 = std::clamp(static_cast<int>(std::lround(y * imgH)), 0, imgH - 1);
    const int x1 = std::clamp(static_cast<int>(std::lround((x + width) * imgW)), x0 + 1, imgW);
    const int y1 = std::clamp(static_cast<int>(std::lround((y + height) * imgH)), y0 + 1, imgH);
    if (x1 <= x0 || y1 <= y0) {
        emit trackingInitFailed(QStringLiteral("Tracking box outside frame"));
        return;
    }

    try {
        byn_drone_detector::BBox box;
        box.x0 = static_cast<float>(x0);
        box.y0 = static_cast<float>(y0);
        box.x1 = static_cast<float>(x1);
        box.y1 = static_cast<float>(y1);
        _tracker->init(bgr, box);
        _tracking = true;
        emit trackingStarted(sequence);

        const QVariantMap map = _trackedBoxMap(
            bgrImage, x0, y0, x1 - x0, y1 - y0, 1.0f, false);
        emit trackingUpdated(sequence, map, false, steadyNowNs());
    } catch (const std::exception& error) {
        _tracking = false;
        emit trackingInitFailed(QString::fromStdString(error.what()));
    } catch (...) {
        _tracking = false;
        emit trackingInitFailed(QStringLiteral("LightTracker init failed"));
    }
}

void BynDroneDetectorWorker::stopTracking()
{
    _tracking = false;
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
        emit _stopTrackingRequested();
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
        if (_worker) {
            emit _stopTrackingRequested();
        }
        _clearTrackingState();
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

void BynDroneDetector::startTracking(
    quint64 sequence, double x, double y, double width, double height)
{
    if (!_active || !_worker) {
        emit trackingInitFailed(QStringLiteral("Detector is not active"));
        return;
    }

    const bool hadTracking = _tracking;
    const bool hadLost = _trackingLost;
    const QVariantMap previousBox = _trackedBox;

    _tracking = true;
    _trackingLost = false;
    QVariantMap initialBox;
    initialBox.insert(QStringLiteral("x"), x);
    initialBox.insert(QStringLiteral("y"), y);
    initialBox.insert(QStringLiteral("width"), width);
    initialBox.insert(QStringLiteral("height"), height);
    initialBox.insert(QStringLiteral("lost"), false);
    if (_imageWidth > 0 && _imageHeight > 0) {
        initialBox.insert(QStringLiteral("imageWidth"), _imageWidth);
        initialBox.insert(QStringLiteral("imageHeight"), _imageHeight);
        initialBox.insert(QStringLiteral("pixelX"), static_cast<int>(std::lround(x * _imageWidth)));
        initialBox.insert(QStringLiteral("pixelY"), static_cast<int>(std::lround(y * _imageHeight)));
        initialBox.insert(QStringLiteral("pixelWidth"), static_cast<int>(std::lround(width * _imageWidth)));
        initialBox.insert(QStringLiteral("pixelHeight"), static_cast<int>(std::lround(height * _imageHeight)));
    }
    _trackedBox = initialBox;

    if (!hadTracking) {
        emit trackingChanged();
    }
    if (hadLost) {
        emit trackingLostChanged();
    }
    if (previousBox != _trackedBox) {
        emit trackedBoxChanged();
    }
    if (!_detections.isEmpty()) {
        _detections.clear();
        emit detectionsChanged();
    }
    emit _startTrackingRequested(sequence, x, y, width, height);
}

void BynDroneDetector::stopTracking()
{
    if (_worker) {
        emit _stopTrackingRequested();
    }
    if (_tracking || _trackingLost || !_trackedBox.isEmpty()) {
        _clearTrackingState();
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
    connect(this, &BynDroneDetector::_startTrackingRequested, _worker, &BynDroneDetectorWorker::startTracking, Qt::QueuedConnection);
    connect(this, &BynDroneDetector::_stopTrackingRequested, _worker, &BynDroneDetectorWorker::stopTracking, Qt::QueuedConnection);
    connect(_worker, &BynDroneDetectorWorker::detectionsReady, this, &BynDroneDetector::_onDetectionsReady, Qt::QueuedConnection);
    connect(_worker, &BynDroneDetectorWorker::frameDone, this, &BynDroneDetector::_onFrameDone, Qt::QueuedConnection);
    connect(_worker, &BynDroneDetectorWorker::trackingStarted, this, &BynDroneDetector::_onTrackingStarted, Qt::QueuedConnection);
    connect(_worker, &BynDroneDetectorWorker::trackingInitFailed, this, &BynDroneDetector::_onTrackingInitFailed, Qt::QueuedConnection);
    connect(_worker, &BynDroneDetectorWorker::trackingUpdated, this, &BynDroneDetector::_onTrackingUpdated, Qt::QueuedConnection);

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

    if (_imageWidth != image.width() || _imageHeight != image.height()) {
        _imageWidth = image.width();
        _imageHeight = image.height();
        emit frameSizeChanged();
    }

    _inFlight = true;
    _submittedSequence = ++_frameSequence;
    emit _frameReady(_submittedSequence, image);
}

void BynDroneDetector::_onDetectionsReady(quint64 sequence, const QVariantList& detections)
{
    if (!_active || sequence != _submittedSequence || _tracking) {
        return;
    }

    if (_detectionsSequence != sequence) {
        _detectionsSequence = sequence;
        emit frameSequenceChanged();
    }

    if (_detections == detections) {
        return;
    }

    _detections = detections;
    emit detectionsChanged();
}

void BynDroneDetector::_onFrameDone(quint64 sequence)
{
    if (!_active || sequence == _submittedSequence) {
        _inFlight = false;
    }
}

void BynDroneDetector::_onTrackingStarted(quint64 sequence)
{
    Q_UNUSED(sequence);
    if (!_active || !_tracking) {
        return;
    }
    emit trackingStarted();
}

void BynDroneDetector::_onTrackingInitFailed(const QString& reason)
{
    if (!_active || !_tracking) {
        return;
    }
    _clearTrackingState();
    emit trackingInitFailed(reason);
}

void BynDroneDetector::_onTrackingUpdated(
    quint64 sequence, const QVariantMap& box, bool lost, qint64 stampNs)
{
    if (!_active || !_tracking) {
        return;
    }

    if (_trackedBox != box) {
        _trackedBox = box;
        emit trackedBoxChanged();
    }
    if (_trackingLost != lost) {
        _trackingLost = lost;
        emit trackingLostChanged();
    }
    emit trackingUpdated(sequence, box, lost, stampNs);
}

void BynDroneDetector::_clearTrackingState()
{
    const bool hadTracking = _tracking;
    const bool hadLost = _trackingLost;
    const bool hadBox = !_trackedBox.isEmpty();

    _tracking = false;
    _trackingLost = false;
    _trackedBox.clear();

    if (hadTracking) {
        emit trackingChanged();
    }
    if (hadLost) {
        emit trackingLostChanged();
    }
    if (hadBox) {
        emit trackedBoxChanged();
    }
}
