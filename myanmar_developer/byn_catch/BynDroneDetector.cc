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

#include "VideoFrameCpuConvert.h"
#include "byn_drone_detector/debug_log.hpp"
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
        QDir::cleanPath(appDir + QStringLiteral("/../share/byn_drone_detector/model/yolov5/mujoco_drone.onnx")),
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
        QDir::cleanPath(appDir + QStringLiteral("/../share/byn_drone_detector/model/light_track")),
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

void BynDroneDetectorWorker::_resetTrackValidation()
{
    _hasLastTrackedBox = false;
    _lastTrackedCenterX = 0.0;
    _lastTrackedCenterY = 0.0;
    _lastTrackedWidth = 0;
    _lastTrackedHeight = 0;
}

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
    BYN_DEBUG_DETECTOR("model path=" << modelPath.toStdString());
    if (modelPath.isEmpty()) {
        qWarning() << "BynDroneDetector: detector model file not found";
        _initFailed = true;
        return false;
    }

    try {
        byn_drone_detector::DroneDetectorConfig config;
        config.model_path = modelPath.toStdString();
        config.conf_threshold = 0.8f;
        config.iou_threshold = 0.45f;
        config.input_width = 640;
        config.input_height = 640;

        _detector = std::make_unique<byn_drone_detector::DroneDetector>(config);
        BYN_DEBUG_DETECTOR("model loaded path=" << modelPath.toStdString()
            << " conf_threshold=" << config.conf_threshold
            << " iou_threshold=" << config.iou_threshold
            << " input=" << config.input_width << "x" << config.input_height);
    } catch (const std::exception& error) {
        BYN_DEBUG_DETECTOR("model load failed path=" << modelPath.toStdString()
            << " error=" << error.what());
        qWarning() << "BynDroneDetector: failed to load detector model" << modelPath << error.what();
        _initFailed = true;
        return false;
    } catch (...) {
        BYN_DEBUG_DETECTOR("model load failed path=" << modelPath.toStdString());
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
    BYN_DEBUG_LIGHT_TRACKER("model dir=" << modelDir.toStdString());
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
        BYN_DEBUG_LIGHT_TRACKER("models loaded dir=" << modelDir.toStdString());
    } catch (const std::exception& error) {
        BYN_DEBUG_LIGHT_TRACKER("model load failed dir=" << modelDir.toStdString()
            << " error=" << error.what());
        qWarning() << "BynDroneDetector: failed to load LightTracker models" << modelDir << error.what();
        _trackerFailed = true;
        return false;
    } catch (...) {
        BYN_DEBUG_LIGHT_TRACKER("model load failed dir=" << modelDir.toStdString());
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
    _processImage(sequence, image);
}

void BynDroneDetectorWorker::_processImage(quint64 sequence, const QImage& image)
{
    if (!image.isNull()) {
        _rememberFrame(sequence, image);
    }

    const auto finishFrame = [this, sequence]() { emit frameDone(sequence); };
#ifdef ROM_DEBUG
    static int debugFrameCount = 0;
    const bool debugFrameLog = (debugFrameCount < 5 || debugFrameCount % 25 == 0);
    ++debugFrameCount;
#endif

    const QImage bgrImage = image.convertToFormat(QImage::Format_BGR888);
    if (bgrImage.isNull()) {
        BYN_DEBUG_DETECTOR("image conversion failed frame=" << sequence);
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
            const bool rawLost = _tracker->lost() || !std::isfinite(score) || score <= 0.0f;

            const int w = std::max(1, static_cast<int>(std::lround(size.x)));
            const int h = std::max(1, static_cast<int>(std::lround(size.y)));
            const int x = static_cast<int>(std::lround(pos.x - w / 2.0));
            const int y = static_cast<int>(std::lround(pos.y - h / 2.0));

            bool lost = rawLost;
            [[maybe_unused]] const char* rejectReason = nullptr;
            if (!lost) {
                const int width = image.width();
                const int height = image.height();
                const bool largeBox = w >= width * 0.15 || h >= height * 0.15;
                const int previousW = _hasLastTrackedBox ? _lastTrackedWidth : 0;
                const int previousH = _hasLastTrackedBox ? _lastTrackedHeight : 0;
                const int maxBoxDim = std::max({w, h, previousW, previousH});
                // Keep a small border margin to reject drift at the frame edge,
                // but allow large close targets that are still mostly visible.
                const int marginX = std::max(2, static_cast<int>(std::lround(width * 0.01)));
                const int marginY = std::max(2, static_cast<int>(std::lround(height * 0.01)));
                const int overflowX = largeBox
                    ? std::max(4, static_cast<int>(std::lround(w * 0.15))) : marginX;
                const int overflowY = largeBox
                    ? std::max(4, static_cast<int>(std::lround(h * 0.15))) : marginY;
                const bool centerInside =
                    pos.x >= 0 && pos.x <= width && pos.y >= 0 && pos.y <= height;
                if (!centerInside || x < -overflowX || y < -overflowY ||
                    x + w > width + overflowX || y + h > height + overflowY) {
                    lost = true;
                    rejectReason = "out_of_bounds";
                } else if (!largeBox &&
                           (x <= marginX || y <= marginY ||
                            x + w >= width - marginX || y + h >= height - marginY)) {
                    lost = true;
                    rejectReason = "near_edge";
                } else if (_hasLastTrackedBox) {
                    const double centerJump = std::hypot(
                        pos.x - _lastTrackedCenterX, pos.y - _lastTrackedCenterY);
                    // Close/large targets move across the image quickly, so
                    // scale the allowed center jump with the box size instead
                    // of rejecting a valid close target with a fixed 72 px.
                    const double maxCenterJump = largeBox
                        ? std::max(70.0, static_cast<double>(maxBoxDim))
                        : std::max(70.0, 0.10 * static_cast<double>(std::max(width, height)));
                    if (centerJump > maxCenterJump) {
                        lost = true;
                        rejectReason = "center_jump";
                    } else if (_lastTrackedWidth > 0 && _lastTrackedHeight > 0) {
                        const double widthRatio = static_cast<double>(w) / _lastTrackedWidth;
                        const double heightRatio = static_cast<double>(h) / _lastTrackedHeight;
                        const double maxSizeRatio = largeBox ? 2.2 : 1.6;
                        if (widthRatio > maxSizeRatio || widthRatio < 1.0 / maxSizeRatio ||
                            heightRatio > maxSizeRatio || heightRatio < 1.0 / maxSizeRatio) {
                            lost = true;
                            rejectReason = "size_jump";
                        }
                    }
                }
            }

            if (!lost) {
                _hasLastTrackedBox = true;
                _lastTrackedCenterX = pos.x;
                _lastTrackedCenterY = pos.y;
                _lastTrackedWidth = w;
                _lastTrackedHeight = h;
            }

#ifdef ROM_DEBUG
            if (debugFrameLog || rejectReason) {
                BYN_DEBUG_LIGHT_TRACKER("track frame=" << sequence
                    << " pos=(" << pos.x << "," << pos.y << ")"
                    << " size=(" << size.x << "," << size.y << ")"
                    << " box=(" << x << "," << y << "," << w << "," << h << ")"
                    << " score=" << score << " lost=" << lost
                    << " reason=" << (rejectReason ? rejectReason : "none"));
            }
#endif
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
#ifdef ROM_DEBUG
        if (debugFrameLog) {
            BYN_DEBUG_DETECTOR("detect frame=" << sequence
                << " bgr=" << bgr.cols << "x" << bgr.rows);
        }
#endif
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
#ifdef ROM_DEBUG
        if (debugFrameLog) {
            BYN_DEBUG_DETECTOR("detect result frame=" << sequence
                << " boxes=" << results.size());
        }
#endif
    } catch (const std::exception& error) {
        BYN_DEBUG_DETECTOR("detect failed frame=" << sequence << " error=" << error.what());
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
    BYN_DEBUG_LIGHT_TRACKER("startTracking seq=" << sequence
        << " normalized=(" << x << "," << y << "," << width << "," << height << ")");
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
        _resetTrackValidation();
        BYN_DEBUG_LIGHT_TRACKER("init ok seq=" << sequence
            << " pixel=(" << x0 << "," << y0 << "," << (x1 - x0) << "," << (y1 - y0)
            << ") image=" << imgW << "x" << imgH);
        emit trackingStarted(sequence);

        const QVariantMap map = _trackedBoxMap(
            bgrImage, x0, y0, x1 - x0, y1 - y0, 1.0f, false);
        emit trackingUpdated(sequence, map, false, steadyNowNs());
    } catch (const std::exception& error) {
        BYN_DEBUG_LIGHT_TRACKER("init failed seq=" << sequence << " error=" << error.what());
        _tracking = false;
        emit trackingInitFailed(QString::fromStdString(error.what()));
    } catch (...) {
        BYN_DEBUG_LIGHT_TRACKER("init failed seq=" << sequence);
        _tracking = false;
        emit trackingInitFailed(QStringLiteral("LightTracker init failed"));
    }
}

void BynDroneDetectorWorker::stopTracking()
{
    BYN_DEBUG_LIGHT_TRACKER("stopTracking");
    _tracking = false;
    _resetTrackValidation();
}

BynDroneDetector::BynDroneDetector(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<QVideoFrame>("QVideoFrame");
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
    BYN_DEBUG_DETECTOR("setActive=" << active << " sink=" << (_videoSink ? true : false));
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
    if (videoSinkObject && !videoSink) {
        qWarning() << "BynDroneDetector: invalid video sink" << videoSinkObject;
        return;
    }
    if (_videoSink == videoSink) {
        return;
    }
    BYN_DEBUG_VIDEO("detector sink=" << (const void*)videoSink
        << " active=" << _active << " worker=" << (_worker ? true : false));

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

    BYN_DEBUG_LIGHT_TRACKER("request track seq=" << sequence
        << " normalized=(" << x << "," << y << "," << width << "," << height << ")");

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

    BYN_DEBUG_VIDEO("starting detector worker thread");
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

#ifdef ROM_DEBUG
    static int debugTransportFrameCount = 0;
    if (debugTransportFrameCount == 0 || debugTransportFrameCount % 100 == 0) {
        BYN_DEBUG_VIDEO("video frame=" << debugTransportFrameCount
            << " size=" << frame.size().width() << "x" << frame.size().height());
    }
    ++debugTransportFrameCount;
#endif

    const QSize frameSize = frame.size();
    if (!frameSize.isValid() || frameSize.isEmpty()) {
        return;
    }
    if (_imageWidth != frameSize.width() || _imageHeight != frameSize.height()) {
        _imageWidth = frameSize.width();
        _imageHeight = frameSize.height();
        emit frameSizeChanged();
    }

    // Convert the CPU camera frame on the GUI thread so the QVideoFrame is
    // released immediately. QVideoFrame::toImage() is only a fallback for
    // uncommon/GPU pixel formats; the normal UVC/GStreamer CPU formats are
    // mapped directly to BGR without Qt's RHI offscreen conversion path.
    QImage image = QGCVideoFrameConvert::toBgr888(frame);
    if (image.isNull()) {
        image = frame.toImage();
        if (!image.isNull() && image.format() != QImage::Format_BGR888) {
            image = image.convertToFormat(QImage::Format_BGR888);
        }
    }
    if (image.isNull()) {
        BYN_DEBUG_VIDEO("video frame conversion failed size="
            << frameSize.width() << "x" << frameSize.height());
        return;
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
#ifdef ROM_DEBUG
    static int debugPublishCount = 0;
    if (debugPublishCount < 10 || debugPublishCount % 25 == 0) {
        BYN_DEBUG_DETECTOR("publish seq=" << sequence << " count=" << detections.size());
    }
    ++debugPublishCount;
#endif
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
