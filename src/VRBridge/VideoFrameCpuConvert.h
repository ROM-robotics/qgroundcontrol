#pragma once

#include <cstddef>
#include <cstring>

#include <QtCore/QtGlobal>
#include <QtGui/QImage>
#include <QtMultimedia/QVideoFrame>
#include <QtMultimedia/QVideoFrameFormat>

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

namespace QGCVideoFrameConvert {

inline bool canConvertOnCpu(const QVideoFrame& frame)
{
    if (!frame.isValid() || frame.handleType() != QVideoFrame::NoHandle ||
        frame.width() <= 0 || frame.height() <= 0) {
        return false;
    }
    switch (frame.pixelFormat()) {
    case QVideoFrameFormat::Format_YUYV:
    case QVideoFrameFormat::Format_UYVY:
    case QVideoFrameFormat::Format_YUV420P:
    case QVideoFrameFormat::Format_YV12:
    case QVideoFrameFormat::Format_NV12:
    case QVideoFrameFormat::Format_NV21:
    case QVideoFrameFormat::Format_BGRA8888:
    case QVideoFrameFormat::Format_BGRA8888_Premultiplied:
    case QVideoFrameFormat::Format_BGRX8888:
    case QVideoFrameFormat::Format_RGBA8888:
    case QVideoFrameFormat::Format_RGBX8888:
    case QVideoFrameFormat::Format_Y8:
        return true;
    default:
        return false;
    }
}

inline void copyPlaneRows(uchar* destination, const uchar* source, int rows,
                          int rowBytes, int sourceStride)
{
    for (int y = 0; y < rows; ++y) {
        std::memcpy(destination + static_cast<size_t>(y) * static_cast<size_t>(rowBytes),
                    source + static_cast<size_t>(y) * static_cast<size_t>(sourceStride),
                    static_cast<size_t>(rowBytes));
    }
}

// Converts a CPU-backed QVideoFrame to a BGR888 QImage without going through
// QVideoFrame::toImage(). Qt 6.11's toImage() creates/uses a thread-local RHI
// offscreen conversion pass and caches state inside the shared frame object;
// doing that on a worker thread can stall the video pipeline. The mapped CPU
// planes are copied into a standalone QImage, so the source frame can be
// released as soon as this returns.
inline QImage toBgr888(const QVideoFrame& frame)
{
    if (!canConvertOnCpu(frame)) {
        return QImage();
    }

    QVideoFrame mapped = frame;
    if (!mapped.map(QVideoFrame::ReadOnly)) {
        return QImage();
    }
    struct MapGuard {
        QVideoFrame* frame;
        ~MapGuard() { frame->unmap(); }
    } guard{&mapped};

    QImage result(mapped.width(), mapped.height(), QImage::Format_BGR888);
    if (result.isNull()) {
        return QImage();
    }
    cv::Mat destination(result.height(), result.width(), CV_8UC3, result.bits(),
                        static_cast<size_t>(result.bytesPerLine()));

    const int width = mapped.width();
    const int height = mapped.height();
    const uchar* plane0 = mapped.bits(0);
    if (!plane0) {
        return QImage();
    }
    const int stride0 = mapped.bytesPerLine(0);

    try {
        switch (mapped.pixelFormat()) {
        case QVideoFrameFormat::Format_YUYV: {
            cv::Mat source(height, width, CV_8UC2,
                           const_cast<uchar*>(plane0), static_cast<size_t>(stride0));
            cv::cvtColor(source, destination, cv::COLOR_YUV2BGR_YUYV);
            return result;
        }
        case QVideoFrameFormat::Format_UYVY: {
            cv::Mat source(height, width, CV_8UC2,
                           const_cast<uchar*>(plane0), static_cast<size_t>(stride0));
            cv::cvtColor(source, destination, cv::COLOR_YUV2BGR_UYVY);
            return result;
        }
        case QVideoFrameFormat::Format_NV12:
        case QVideoFrameFormat::Format_NV21: {
            const uchar* plane1 = mapped.planeCount() > 1 ? mapped.bits(1) : nullptr;
            if (!plane1 || (width % 2) != 0 || (height % 2) != 0) {
                return QImage();
            }
            cv::Mat yPlane(height, width, CV_8UC1,
                           const_cast<uchar*>(plane0), static_cast<size_t>(stride0));
            cv::Mat uvPlane(height / 2, width / 2, CV_8UC2,
                            const_cast<uchar*>(plane1),
                            static_cast<size_t>(mapped.bytesPerLine(1)));
            const int code = mapped.pixelFormat() == QVideoFrameFormat::Format_NV12
                ? cv::COLOR_YUV2BGR_NV12 : cv::COLOR_YUV2BGR_NV21;
            cv::cvtColorTwoPlane(yPlane, uvPlane, destination, code);
            return result;
        }
        case QVideoFrameFormat::Format_YUV420P:
        case QVideoFrameFormat::Format_YV12: {
            const uchar* plane1 = mapped.planeCount() > 1 ? mapped.bits(1) : nullptr;
            const uchar* plane2 = mapped.planeCount() > 2 ? mapped.bits(2) : nullptr;
            if (!plane1 || !plane2 || (width % 2) != 0 || (height % 2) != 0) {
                return QImage();
            }
            const int uvHeight = height / 2;
            const int uvWidth = width / 2;
            cv::Mat i420(height * 3 / 2, width, CV_8UC1);
            copyPlaneRows(i420.data, plane0, height, width, stride0);
            const uchar* uPlane = mapped.pixelFormat() == QVideoFrameFormat::Format_YV12
                ? plane2 : plane1;
            const uchar* vPlane = mapped.pixelFormat() == QVideoFrameFormat::Format_YV12
                ? plane1 : plane2;
            const int uStride = mapped.pixelFormat() == QVideoFrameFormat::Format_YV12
                ? mapped.bytesPerLine(2) : mapped.bytesPerLine(1);
            const int vStride = mapped.pixelFormat() == QVideoFrameFormat::Format_YV12
                ? mapped.bytesPerLine(1) : mapped.bytesPerLine(2);
            uchar* destinationU = i420.data + width * height;
            uchar* destinationV = destinationU + uvWidth * uvHeight;
            copyPlaneRows(destinationU, uPlane, uvHeight, uvWidth, uStride);
            copyPlaneRows(destinationV, vPlane, uvHeight, uvWidth, vStride);
            cv::cvtColor(i420, destination, cv::COLOR_YUV2BGR_I420);
            return result;
        }
        case QVideoFrameFormat::Format_BGRA8888:
        case QVideoFrameFormat::Format_BGRA8888_Premultiplied:
        case QVideoFrameFormat::Format_BGRX8888: {
            cv::Mat source(height, width, CV_8UC4,
                           const_cast<uchar*>(plane0), static_cast<size_t>(stride0));
            cv::cvtColor(source, destination, cv::COLOR_BGRA2BGR);
            return result;
        }
        case QVideoFrameFormat::Format_RGBA8888:
        case QVideoFrameFormat::Format_RGBX8888: {
            cv::Mat source(height, width, CV_8UC4,
                           const_cast<uchar*>(plane0), static_cast<size_t>(stride0));
            cv::cvtColor(source, destination, cv::COLOR_RGBA2BGR);
            return result;
        }
        case QVideoFrameFormat::Format_Y8: {
            cv::Mat source(height, width, CV_8UC1,
                           const_cast<uchar*>(plane0), static_cast<size_t>(stride0));
            cv::cvtColor(source, destination, cv::COLOR_GRAY2BGR);
            return result;
        }
        default:
            return QImage();
        }
    } catch (const cv::Exception&) {
        return QImage();
    } catch (...) {
        return QImage();
    }
}

}  // namespace QGCVideoFrameConvert
