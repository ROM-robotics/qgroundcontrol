#include "VRBridgeController.h"

#include "VRVideoBridge.h"

#include "BynCatchStatus.h"

#include <algorithm>

#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonParseError>
#include <QtCore/QProcessEnvironment>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtQml/QJSEngine>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

#include "Fact.h"
#include "MavlinkSettings.h"
#include "QGCLoggingCategory.h"
#include "SettingsManager.h"
#include "VideoSettings.h"

#ifdef QGC_ENABLE_VR

QGC_LOGGING_CATEGORY(VRBridgeControllerLog, "VRBridge.Controller")

namespace {

constexpr const char* kSettingsGroup = "VRBridge";
constexpr const char* kDefaultForwardHost = "127.0.0.1";
constexpr int kDefaultForwardPort = 14551;
constexpr int kSocketRetryIntervalMs = 250;
constexpr int kStatusPollIntervalMs = 1000;
constexpr int kVisionTriggerPollIntervalMs = 20;

}  // namespace

Q_GLOBAL_STATIC(VRBridgeController, s_vrBridgeController)

VRBridgeController::VRBridgeController(QObject* parent)
    : QObject(parent)
{
    _videoBridge = new VRVideoBridge(this);
    _videoShmPath = _defaultVideoShmPath();

    _socketRetryTimer.setInterval(kSocketRetryIntervalMs);
    _statusPollTimer.setInterval(kStatusPollIntervalMs);
    _statusPollTimer.setSingleShot(false);
    _visionTriggerTimer.setInterval(kVisionTriggerPollIntervalMs);
    _visionTriggerTimer.setSingleShot(false);

    (void) connect(&_process, &QProcess::started, this, &VRBridgeController::_onProcessStarted);
    (void) connect(&_process, &QProcess::finished, this, &VRBridgeController::_onProcessFinished);
    (void) connect(&_process, &QProcess::errorOccurred, this, &VRBridgeController::_onProcessErrorOccurred);
    (void) connect(&_process, &QProcess::readyReadStandardOutput, this,
                   &VRBridgeController::_onProcessReadyReadStandardOutput);
    (void) connect(&_process, &QProcess::readyReadStandardError, this,
                   &VRBridgeController::_onProcessReadyReadStandardError);

    (void) connect(&_socket, &QLocalSocket::connected, this, &VRBridgeController::_onSocketConnected);
    (void) connect(&_socket, &QLocalSocket::disconnected, this, &VRBridgeController::_onSocketDisconnected);
    (void) connect(&_socket, &QLocalSocket::readyRead, this, &VRBridgeController::_onSocketReadyRead);
    (void) connect(&_socket, &QLocalSocket::errorOccurred, this, &VRBridgeController::_onSocketErrorOccurred);

    (void) connect(&_socketRetryTimer, &QTimer::timeout, this, &VRBridgeController::_tryConnectSocket);
    (void) connect(&_statusPollTimer, &QTimer::timeout, this, &VRBridgeController::_pollStatus);
    (void) connect(&_visionTriggerTimer, &QTimer::timeout, this, &VRBridgeController::_pollVisionSelection);

    BynCatchStatus* catchStatus = BynCatchStatus::instance();
    (void) connect(catchStatus, &BynCatchStatus::runningChanged, this, &VRBridgeController::_syncVisionOverlay);
    (void) connect(catchStatus, &BynCatchStatus::detectionsChanged, this, &VRBridgeController::_syncVisionOverlay);
    (void) connect(catchStatus, &BynCatchStatus::frameSequenceChanged, this, &VRBridgeController::_syncVisionOverlay);
    (void) connect(catchStatus, &BynCatchStatus::frameSizeChanged, this, &VRBridgeController::_syncVisionOverlay);
    (void) connect(catchStatus, &BynCatchStatus::trackingChanged, this, &VRBridgeController::_syncVisionOverlay);
    (void) connect(catchStatus, &BynCatchStatus::trackedBoxChanged, this, &VRBridgeController::_syncVisionOverlay);
    (void) connect(catchStatus, &BynCatchStatus::trackingLostChanged, this, &VRBridgeController::_syncVisionOverlay);
    (void) connect(catchStatus, &BynCatchStatus::caughtChanged, this, &VRBridgeController::_syncVisionOverlay);

    if (QCoreApplication* app = QCoreApplication::instance()) {
        (void) connect(app, &QCoreApplication::aboutToQuit, this, &VRBridgeController::_shutdownProcess,
                       Qt::UniqueConnection);
    }

    _loadSettings();
    refreshHostSettings();
}

VRBridgeController::~VRBridgeController()
{
    _shutdownProcess();
}

VRBridgeController* VRBridgeController::instance()
{
    return s_vrBridgeController();
}

VRBridgeController* VRBridgeController::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/)
{
    VRBridgeController* controller = instance();
    QJSEngine::setObjectOwnership(controller, QJSEngine::CppOwnership);
    return controller;
}

QString VRBridgeController::_defaultExecutablePath()
{
    const QString envPath = qEnvironmentVariable("META_VR_QGCS_BIN");
    if (!envPath.isEmpty()) {
        return envPath;
    }
    const QString found = QStandardPaths::findExecutable(QStringLiteral("meta-vr-qgcs"));
    if (!found.isEmpty()) {
        return found;
    }

    const QDir appDir(QCoreApplication::applicationDirPath());
    const QStringList candidates = {
        // Bundled AppImage installed under share (kept out of usr/bin so outer
        // AppImage tooling never rewrites the nested AppImage ELF payload).
        appDir.absoluteFilePath(QStringLiteral("../share/meta_vr_qgcs/meta-vr-qgcs.AppImage")),
        appDir.absoluteFilePath(QStringLiteral("meta-vr-qgcs.AppImage")),
        appDir.absoluteFilePath(QStringLiteral("../meta-vr-qgcs.AppImage")),
        appDir.absoluteFilePath(QStringLiteral("meta-vr-qgcs")),
        // Source tree / submodule development builds.
        appDir.absoluteFilePath(QStringLiteral("../../../meta_vr_qgcs/build/meta-vr-qgcs")),
        appDir.absoluteFilePath(QStringLiteral("../../meta_vr_qgcs/build/meta-vr-qgcs")),
        appDir.absoluteFilePath(QStringLiteral("../../myanmar_developer/meta_vr_qgcs/build/meta-vr-qgcs")),
        QDir::current().absoluteFilePath(QStringLiteral("../meta_vr_qgcs/build/meta-vr-qgcs")),
        QDir::current().absoluteFilePath(QStringLiteral("myanmar_developer/meta_vr_qgcs/build/meta-vr-qgcs")),
    };
    for (const QString& candidate : candidates) {
        const QFileInfo candidateInfo(candidate);
        if (candidateInfo.exists() && candidateInfo.isExecutable()) {
            return candidateInfo.canonicalFilePath();
        }
    }
#ifdef QGC_META_VR_QGCS_DEFAULT_BIN
    const QString defaultPath = QStringLiteral(QGC_META_VR_QGCS_DEFAULT_BIN);
    const QFileInfo info(defaultPath);
    if (info.exists() && info.isExecutable()) {
        return info.absoluteFilePath();
    }
#endif
    return {};
}

QString VRBridgeController::_defaultConfigPath()
{
    const QString envPath = qEnvironmentVariable("META_VR_QGC_PROFILE");
    if (!envPath.isEmpty()) {
        return envPath;
    }
    const QString executable = _defaultExecutablePath();
    if (!executable.isEmpty()) {
        const QString besideExe = QFileInfo(executable).absoluteDir().absoluteFilePath(QStringLiteral("../profiles/app.yaml"));
        if (QFileInfo::exists(besideExe)) {
            return QFileInfo(besideExe).canonicalFilePath();
        }
    }
#ifdef QGC_META_VR_QGCS_DEFAULT_PROFILE
    const QString defaultPath = QStringLiteral(QGC_META_VR_QGCS_DEFAULT_PROFILE);
    if (QFileInfo::exists(defaultPath)) {
        return QFileInfo(defaultPath).absoluteFilePath();
    }
#endif
    return {};
}

QString VRBridgeController::_defaultControlSocketPath()
{
    QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty()) {
        runtimeDir = QDir::tempPath();
    }
#ifdef Q_OS_UNIX
    const QString user = QString::number(::getuid());
#else
    const QString user = qEnvironmentVariable("USERNAME", QStringLiteral("user"));
#endif
    return QDir(runtimeDir).filePath(QStringLiteral("meta-vr-qgcs-%1.sock").arg(user));
}

QString VRBridgeController::_defaultVideoShmPath()
{
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (QFileInfo(QStringLiteral("/dev/shm")).isDir()) {
        baseDir = QStringLiteral("/dev/shm");
    } else if (baseDir.isEmpty()) {
        baseDir = QDir::tempPath();
    }
#ifdef Q_OS_UNIX
    const QString id = QStringLiteral("%1-%2").arg(::getuid()).arg(QCoreApplication::applicationPid());
#else
    const QString id = QString::number(QCoreApplication::applicationPid());
#endif
    return QDir(baseDir).filePath(QStringLiteral("qgc-vr-video-%1.shm").arg(id));
}

void VRBridgeController::_loadSettings()
{
    QSettings settings;
    settings.beginGroup(QString::fromLatin1(kSettingsGroup));

    const QString savedExecutablePath = settings.value(QStringLiteral("executablePath")).toString();
    const QFileInfo savedExecutableInfo(savedExecutablePath);
    if (!savedExecutablePath.isEmpty() &&
        !savedExecutablePath.contains(QStringLiteral("/.mount_")) &&
        savedExecutableInfo.exists() && savedExecutableInfo.isExecutable()) {
        _executablePath = savedExecutablePath;
    } else {
        _executablePath = _defaultExecutablePath();
    }
    _configPath = settings.contains(QStringLiteral("configPath"))
        ? settings.value(QStringLiteral("configPath")).toString()
        : _defaultConfigPath();
    _videoSourceMode = settings.value(QStringLiteral("videoSourceMode"),
                                      QStringLiteral("qgc")).toString();
    if (_videoSourceMode != QStringLiteral("qgc") &&
        _videoSourceMode != QStringLiteral("direct")) {
        _videoSourceMode = QStringLiteral("qgc");
    }
    _videoUri = settings.value(QStringLiteral("videoUri")).toString();
    _videoPipeline = settings.value(QStringLiteral("videoPipeline")).toString();
    _autoStartWivrn = settings.value(QStringLiteral("autoStartWivrn"), true).toBool();
    settings.endGroup();

    _socketPath = _defaultControlSocketPath();
}

void VRBridgeController::_saveSettings() const
{
    QSettings settings;
    settings.beginGroup(QString::fromLatin1(kSettingsGroup));
    const QString executableToSave = _executablePath.contains(QStringLiteral("/.mount_"))
        ? QString()
        : _executablePath;
    settings.setValue(QStringLiteral("executablePath"), executableToSave);
    settings.setValue(QStringLiteral("configPath"), _configPath);
    settings.setValue(QStringLiteral("videoSourceMode"), _videoSourceMode);
    settings.setValue(QStringLiteral("videoUri"), _videoUri);
    settings.setValue(QStringLiteral("videoPipeline"), _videoPipeline);
    settings.setValue(QStringLiteral("autoStartWivrn"), _autoStartWivrn);
    settings.endGroup();
}

void VRBridgeController::setExecutablePath(const QString& path)
{
    if (_executablePath == path) {
        return;
    }
    _executablePath = path;
    emit executablePathChanged();
    _saveSettings();
}

void VRBridgeController::setConfigPath(const QString& path)
{
    if (_configPath == path) {
        return;
    }
    _configPath = path;
    emit configPathChanged();
    _saveSettings();
}

void VRBridgeController::setVideoSourceMode(const QString& mode)
{
    const QString normalized = (mode == QStringLiteral("direct"))
        ? QStringLiteral("direct")
        : QStringLiteral("qgc");
    if (_videoSourceMode == normalized) {
        return;
    }
    _videoSourceMode = normalized;
    emit videoSourceModeChanged();
    _saveSettings();
}

void VRBridgeController::setVideoUri(const QString& uri)
{
    if (_videoUri == uri) {
        return;
    }
    _videoUri = uri;
    emit videoUriChanged();
    _saveSettings();
}

void VRBridgeController::setVideoPipeline(const QString& pipeline)
{
    if (_videoPipeline == pipeline) {
        return;
    }
    _videoPipeline = pipeline;
    emit videoPipelineChanged();
    _saveSettings();
}

void VRBridgeController::setAutoStartWivrn(bool enabled)
{
    if (_autoStartWivrn == enabled) {
        return;
    }
    _autoStartWivrn = enabled;
    emit autoStartWivrnChanged();
    _saveSettings();
}

void VRBridgeController::_setWivrnStatus(const QString& status)
{
    if (_wivrnStatus == status) {
        return;
    }
    _wivrnStatus = status;
    emit wivrnStatusChanged();
}

bool VRBridgeController::_isWivrnServerRunning() const
{
#ifdef Q_OS_UNIX
    const QString pgrep = QStandardPaths::findExecutable(QStringLiteral("pgrep"));
    if (!pgrep.isEmpty()) {
        QProcess probe;
        probe.start(pgrep, {QStringLiteral("-x"), QStringLiteral("wivrn-server")});
        const bool finished = probe.waitForStarted(300) && probe.waitForFinished(500);
        const bool running = finished && probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0;
        if (probe.state() != QProcess::NotRunning) {
            probe.kill();
            probe.waitForFinished(200);
        }
        if (finished) {
            return running;
        }
    }
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtimeDir.isEmpty()) {
        const QString ipcSocket = QDir(runtimeDir).filePath(QStringLiteral("wivrn/comp_ipc"));
        if (QFileInfo::exists(ipcSocket)) {
            return true;
        }
    }
#endif
    return false;
}

void VRBridgeController::_ensureWivrnRunning()
{
    if (!_autoStartWivrn) {
        _setWivrnStatus(tr("Auto-start disabled"));
        return;
    }
    if (_isWivrnServerRunning()) {
        _setWivrnStatus(tr("Running"));
        return;
    }

    const QString flatpak = QStandardPaths::findExecutable(QStringLiteral("flatpak"));
    if (!flatpak.isEmpty()) {
        QProcess probe;
        probe.start(flatpak, {QStringLiteral("info"), QStringLiteral("io.github.wivrn.wivrn")});
        const bool installed = probe.waitForStarted(500) && probe.waitForFinished(1500) &&
            probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0;
        if (probe.state() != QProcess::NotRunning) {
            probe.kill();
            probe.waitForFinished(200);
        }
        if (installed) {
            const QStringList args = {
                QStringLiteral("run"),
                QStringLiteral("--command=wivrn-server"),
                QStringLiteral("io.github.wivrn.wivrn"),
                QStringLiteral("--early-active-runtime"),
            };
            if (QProcess::startDetached(flatpak, args)) {
                _setWivrnStatus(tr("Starting WiVRn server (Flatpak)"));
                qCInfo(VRBridgeControllerLog) << "Started WiVRn Flatpak server";
                return;
            }
        }
    }

    const QString native = QStandardPaths::findExecutable(QStringLiteral("wivrn-server"));
    if (!native.isEmpty()) {
        if (QProcess::startDetached(native, {QStringLiteral("--early-active-runtime")})) {
            _setWivrnStatus(tr("Starting WiVRn server"));
            qCInfo(VRBridgeControllerLog) << "Started native wivrn-server";
            return;
        }
    }

    _setWivrnStatus(tr("Not found; start WiVRn manually"));
    qCWarning(VRBridgeControllerLog) << "WiVRn server not found; VR companion will wait for an OpenXR runtime";
}

void VRBridgeController::setVideoSourceSink(QObject* videoSink, QObject* owner)
{
    if (_videoBridge) {
        _videoBridge->setVideoSink(videoSink, owner);
    }
}

void VRBridgeController::releaseVideoSourceSink(QObject* owner)
{
    if (_videoBridge) {
        _videoBridge->releaseVideoSink(owner);
    }
}

bool VRBridgeController::_parseHostPort(const QString& value, QString& host, int& port)
{
    const QString trimmed = value.trimmed();
    const qsizetype colon = trimmed.lastIndexOf(QLatin1Char(':'));
    if (colon <= 0 || colon == trimmed.size() - 1) {
        return false;
    }
    const QString hostPart = trimmed.left(colon).trimmed();
    const QString portPart = trimmed.mid(colon + 1).trimmed();
    bool ok = false;
    const int parsedPort = portPart.toInt(&ok);
    if (!ok || parsedPort <= 0 || parsedPort > 65535) {
        return false;
    }
    host = hostPart;
    port = parsedPort;
    return !host.isEmpty();
}

void VRBridgeController::_readForwardingSettings(bool enableIfNeeded)
{
    SettingsManager* settingsManager = SettingsManager::instance();
    MavlinkSettings* mavlinkSettings = settingsManager ? settingsManager->mavlinkSettings() : nullptr;
    if (!mavlinkSettings) {
        _forwardingEnabled = false;
        _mavlinkListen = QStringLiteral("127.0.0.1:14551");
        _forwardingWarning = tr("QGC MAVLink settings are not available");
        emit hostSettingsChanged();
        return;
    }

    Fact* forwardFact = mavlinkSettings->forwardMavlink();
    if (enableIfNeeded && forwardFact && !forwardFact->rawValue().toBool()) {
        forwardFact->setRawValue(true);
        qCInfo(VRBridgeControllerLog) << "Enabled QGC MAVLink forwarding for VR telemetry";
    }
    _forwardingEnabled = forwardFact ? forwardFact->rawValue().toBool() : false;

    Fact* hostFact = mavlinkSettings->forwardMavlinkHostName();
    QString hostText = hostFact ? hostFact->rawValue().toString().trimmed() : QString();
    QString host;
    int port = kDefaultForwardPort;
    if (!_parseHostPort(hostText, host, port)) {
        host = QString::fromLatin1(kDefaultForwardHost);
        port = kDefaultForwardPort;
        if (enableIfNeeded && hostFact) {
            hostFact->setRawValue(QStringLiteral("%1:%2").arg(host).arg(port));
            qCInfo(VRBridgeControllerLog) << "Set MAVLink forward host to" << hostText;
        }
    }

    const bool loopback = (host == QStringLiteral("localhost") || host == QStringLiteral("127.0.0.1") ||
                           host == QStringLiteral("::1") || host == QStringLiteral("0.0.0.0"));
    const QString bindHost = loopback ? (host == QStringLiteral("0.0.0.0") ? host : QStringLiteral("127.0.0.1"))
                                      : QStringLiteral("0.0.0.0");
    _mavlinkListen = QStringLiteral("%1:%2").arg(bindHost).arg(port);

    if (!_forwardingEnabled) {
        _forwardingWarning = tr("MAVLink forwarding is disabled; Start VR enables it");
    } else if (!loopback) {
        _forwardingWarning = tr("MAVLink forward host %1 is not local; VR listens on %2").arg(host, _mavlinkListen);
    } else {
        _forwardingWarning.clear();
    }
    emit hostSettingsChanged();
}

void VRBridgeController::refreshHostSettings()
{
    _readForwardingSettings(false);
}

QStringList VRBridgeController::_buildArguments(const QString& listenHostPort) const
{
    QStringList args;
    args << QStringLiteral("--qgc-managed");
    if (!_configPath.trimmed().isEmpty()) {
        args << QStringLiteral("--config") << _configPath.trimmed();
    }
    args << QStringLiteral("--mavlink-listen") << listenHostPort;

    if (_videoSourceMode == QStringLiteral("qgc")) {
        args << QStringLiteral("--video-source") << QStringLiteral("qgc")
             << QStringLiteral("--video-shm") << _videoShmPath;
    } else {
        const QString pipeline = _videoPipeline.trimmed();
        QString uri = _videoUri.trimmed();
        if (pipeline.isEmpty() && uri.isEmpty()) {
            SettingsManager* settingsManager = SettingsManager::instance();
            VideoSettings* videoSettings = settingsManager ? settingsManager->videoSettings() : nullptr;
            if (videoSettings && videoSettings->rtspUrl()) {
                uri = videoSettings->rtspUrl()->rawValue().toString().trimmed();
            }
        }
        if (!pipeline.isEmpty()) {
            args << QStringLiteral("--video-pipeline") << pipeline;
        } else if (!uri.isEmpty()) {
            args << QStringLiteral("--video-uri") << uri;
        }
    }
    args << QStringLiteral("--control-socket") << _socketPath;
    return args;
}

void VRBridgeController::_resetStatus()
{
    _state = QStringLiteral("starting");
    _message = tr("Launching VR companion");
    _runtime.clear();
    _system.clear();
    _session.clear();
    _mavlinkLink = false;
    _mavlinkAgeMs = -1.0;
    _videoState.clear();
    _fps = 0.0;
    _videoFps = 0.0;
}

bool VRBridgeController::start()
{
    if (_process.state() != QProcess::NotRunning) {
        _readForwardingSettings(true);
        _ensureWivrnRunning();
        if (_state == QStringLiteral("stopped") || _state == QStringLiteral("error") ||
            _state == QStringLiteral("stopping")) {
            _setLocalState(QStringLiteral("starting-session"), tr("Requesting VR session start"));
            _sendCommand(QStringLiteral("start"), true);
        } else {
            _sendCommand(QStringLiteral("status"), false);
        }
        return true;
    }

    const QString executable = _executablePath.trimmed();
    const QFileInfo executableInfo(executable);
    if (executable.isEmpty() || !executableInfo.exists() || !executableInfo.isExecutable()) {
        const QString message = executable.isEmpty()
            ? tr("meta-vr-qgcs executable path is empty")
            : tr("meta-vr-qgcs executable not found or not executable: %1").arg(executable);
        _setLastError(message);
        _setLocalState(QStringLiteral("error"), message);
        return false;
    }

    _saveSettings();
    _readForwardingSettings(true);
    _ensureWivrnRunning();
    _setLastError(QString());
    if (_videoSourceMode == QStringLiteral("qgc")) {
        QString bridgeError;
        if (!_videoBridge || !_videoBridge->start(_videoShmPath, &bridgeError)) {
            const QString message = bridgeError.isEmpty()
                ? tr("Unable to start QGC video shared memory")
                : bridgeError;
            _setLastError(message);
            _setLocalState(QStringLiteral("error"), message);
            return false;
        }
        _syncVisionOverlay();
        _visionTriggerTimer.start();
    } else if (_videoBridge) {
        _videoBridge->stop();
        _visionTriggerTimer.stop();
    }
    _resetStatus();
    _stdoutBuffer.clear();
    _socketBuffer.clear();
    _stderrBuffer.clear();
    _pendingCommand.clear();
    _shutdownRequested = false;

    const QStringList args = _buildArguments(_mavlinkListen);
    const QString programPath = executableInfo.absoluteFilePath();
    if (programPath.endsWith(QStringLiteral(".AppImage"), Qt::CaseInsensitive)) {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        if (!environment.contains(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN"))) {
            // FUSE mounting is denied in some sandboxed/remote desktop sessions.
            environment.insert(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN"), QStringLiteral("1"));
        }
        _process.setProcessEnvironment(environment);
    } else {
        _process.setProcessEnvironment(QProcessEnvironment::systemEnvironment());
    }
    _process.setProgram(programPath);
    _process.setArguments(args);
    _process.setProcessChannelMode(QProcess::SeparateChannels);
    _process.start();

    qCInfo(VRBridgeControllerLog) << "Starting" << _process.program() << args;
    emit processRunningChanged();
    emit statusChanged();
    _startSocketRetryTimer();
    return true;
}

void VRBridgeController::stop()
{
    if (_process.state() == QProcess::NotRunning) {
        _setLocalState(QStringLiteral("stopped"), tr("VR companion is not running"));
        return;
    }
    _setLocalState(QStringLiteral("stopping"), tr("Stopping VR session"));
    _sendCommand(QStringLiteral("stop"), true);
}

void VRBridgeController::recenter()
{
    if (!_sendCommand(QStringLiteral("recenter"), false)) {
        qCWarning(VRBridgeControllerLog) << "Cannot recenter: control socket is not connected";
    }
}

void VRBridgeController::refreshStatus()
{
    _sendCommand(QStringLiteral("status"), false);
}

void VRBridgeController::_onProcessStarted()
{
    qCInfo(VRBridgeControllerLog) << "Companion process started, pid" << _process.processId();
    emit processRunningChanged();
    _startSocketRetryTimer();
    _tryConnectSocket();
}

void VRBridgeController::_onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    qCInfo(VRBridgeControllerLog) << "Companion process finished, exitCode" << exitCode << "status" << exitStatus;
    _stopSocketTimers();
    _visionTriggerTimer.stop();
    _socket.abort();
    _pendingCommand.clear();
    if (_videoBridge) {
        _videoBridge->stop();
    }
    emit processRunningChanged();

    if (_shutdownRequested || (exitStatus == QProcess::NormalExit && exitCode == 0)) {
        _setLocalState(QStringLiteral("stopped"), tr("VR companion stopped"));
    } else {
        const QString message = tr("VR companion exited unexpectedly (code %1)").arg(exitCode);
        _setLastError(message);
        _setLocalState(QStringLiteral("error"), message);
    }
}

void VRBridgeController::_onProcessErrorOccurred(QProcess::ProcessError error)
{
    if (error == QProcess::FailedToStart) {
        const QString message = tr("Failed to start meta-vr-qgcs: %1").arg(_process.errorString());
        _setLastError(message);
        _setLocalState(QStringLiteral("error"), message);
        _stopSocketTimers();
        _visionTriggerTimer.stop();
        if (_videoBridge) {
            _videoBridge->stop();
        }
        emit processRunningChanged();
    } else if (error != QProcess::Crashed) {
        qCWarning(VRBridgeControllerLog) << "Companion process error" << error << _process.errorString();
    }
}

void VRBridgeController::_appendProcessOutput(QProcess::ProcessChannel channel)
{
    if (channel == QProcess::StandardOutput) {
        _stdoutBuffer += QString::fromUtf8(_process.readAllStandardOutput());
        while (true) {
            const qsizetype newline = _stdoutBuffer.indexOf(QLatin1Char('\n'));
            if (newline < 0) {
                break;
            }
            const QString line = _stdoutBuffer.left(newline).trimmed();
            _stdoutBuffer.remove(0, newline + 1);
            if (line.isEmpty()) {
                continue;
            }
            QJsonParseError parseError{};
            const QJsonDocument document = QJsonDocument::fromJson(line.toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                qCDebug(VRBridgeControllerLog) << "Companion stdout:" << line;
                continue;
            }
            const QJsonObject object = document.object();
            if (object.value(QStringLiteral("event")).toString() == QStringLiteral("status") ||
                object.contains(QStringLiteral("state"))) {
                _applyStatusObject(object);
            }
        }
    } else {
        _stderrBuffer += QString::fromUtf8(_process.readAllStandardError());
        while (true) {
            const qsizetype newline = _stderrBuffer.indexOf(QLatin1Char('\n'));
            if (newline < 0) {
                break;
            }
            const QString line = _stderrBuffer.left(newline).trimmed();
            _stderrBuffer.remove(0, newline + 1);
            if (line.isEmpty()) {
                continue;
            }
            if (line.contains(QStringLiteral("ERROR"), Qt::CaseInsensitive) ||
                line.contains(QStringLiteral("failed"), Qt::CaseInsensitive)) {
                qCWarning(VRBridgeControllerLog) << "Companion stderr:" << line;
            } else {
                qCDebug(VRBridgeControllerLog) << "Companion stderr:" << line;
            }
        }
    }
}

void VRBridgeController::_onProcessReadyReadStandardOutput()
{
    _appendProcessOutput(QProcess::StandardOutput);
}

void VRBridgeController::_onProcessReadyReadStandardError()
{
    _appendProcessOutput(QProcess::StandardError);
}

void VRBridgeController::_startSocketRetryTimer()
{
    if (!_socketRetryTimer.isActive()) {
        _socketRetryTimer.start();
    }
}

void VRBridgeController::_stopSocketTimers()
{
    _socketRetryTimer.stop();
    _statusPollTimer.stop();
}

void VRBridgeController::_connectSocketIfNeeded()
{
    if (_process.state() == QProcess::NotRunning || _socketPath.isEmpty()) {
        return;
    }
    if (_socket.state() == QLocalSocket::ConnectedState ||
        _socket.state() == QLocalSocket::ConnectingState) {
        return;
    }
    _socket.connectToServer(_socketPath);
}

void VRBridgeController::_tryConnectSocket()
{
    _connectSocketIfNeeded();
}

void VRBridgeController::_onSocketConnected()
{
    qCInfo(VRBridgeControllerLog) << "Connected to companion control socket" << _socketPath;
    _socketRetryTimer.stop();
    _statusPollTimer.start();
    _sendCommand(QStringLiteral("status"), false);
    if (!_pendingCommand.isEmpty()) {
        const QString pending = _pendingCommand;
        _pendingCommand.clear();
        _sendCommand(pending, false);
    }
}

void VRBridgeController::_onSocketDisconnected()
{
    qCDebug(VRBridgeControllerLog) << "Companion control socket disconnected";
    _statusPollTimer.stop();
    if (_process.state() != QProcess::NotRunning) {
        _startSocketRetryTimer();
    }
}

void VRBridgeController::_onSocketReadyRead()
{
    _socketBuffer += QString::fromUtf8(_socket.readAll());
    while (true) {
        const qsizetype newline = _socketBuffer.indexOf(QLatin1Char('\n'));
        if (newline < 0) {
            break;
        }
        const QString line = _socketBuffer.left(newline).trimmed();
        _socketBuffer.remove(0, newline + 1);
        if (line.isEmpty()) {
            continue;
        }
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(line.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            qCDebug(VRBridgeControllerLog) << "Control socket reply:" << line;
            continue;
        }
        const QJsonObject object = document.object();
        if (object.contains(QStringLiteral("state"))) {
            _applyStatusObject(object);
        } else if (!object.value(QStringLiteral("ok")).toBool(true) &&
                   object.contains(QStringLiteral("error"))) {
            _setLastError(tr("VR companion command error: %1").arg(object.value(QStringLiteral("error")).toString()));
        }
    }
}

void VRBridgeController::_onSocketErrorOccurred(QLocalSocket::LocalSocketError socketError)
{
    if (socketError != QLocalSocket::ServerNotFoundError &&
        socketError != QLocalSocket::ConnectionRefusedError) {
        qCDebug(VRBridgeControllerLog) << "Control socket error" << socketError << _socket.errorString();
    }
}

void VRBridgeController::_pollStatus()
{
    if (_socket.state() == QLocalSocket::ConnectedState) {
        _sendCommand(QStringLiteral("status"), false);
    }
}

void VRBridgeController::_syncVisionOverlay()
{
    if (!_videoBridge || !_videoBridge->isPublishing()) {
        return;
    }
    BynCatchStatus* catchStatus = BynCatchStatus::instance();
    if (!catchStatus) {
        return;
    }

    VRVideoBridge::VisionOverlay overlay;
    overlay.running = catchStatus->running();
    overlay.tracking = catchStatus->tracking();
    overlay.trackingLost = catchStatus->trackingLost();
    overlay.caught = catchStatus->caught();
    overlay.frameSequence = catchStatus->frameSequence();
    overlay.imageWidth = catchStatus->frameWidth();
    overlay.imageHeight = catchStatus->frameHeight();

    const QVariantList detections = catchStatus->detections();
    overlay.detections.reserve(detections.size());
    for (const QVariant& entry : detections) {
        const QVariantMap map = entry.toMap();
        VRVideoBridge::OverlayBox box;
        box.x = map.value(QStringLiteral("x")).toFloat();
        box.y = map.value(QStringLiteral("y")).toFloat();
        box.width = map.value(QStringLiteral("width")).toFloat();
        box.height = map.value(QStringLiteral("height")).toFloat();
        box.confidence = map.value(QStringLiteral("confidence")).toFloat();
        box.classId = map.value(QStringLiteral("classId"), -1).toInt();
        if (!(box.width > 0.0f) || !(box.height > 0.0f)) {
            continue;
        }
        overlay.detections.append(box);
        if (overlay.detections.size() >= static_cast<qsizetype>(qgc_vr_shm::kMaxDetections)) {
            break;
        }
    }

    const QVariantMap tracked = catchStatus->trackedBox();
    if (!tracked.isEmpty()) {
        VRVideoBridge::OverlayBox box;
        box.x = tracked.value(QStringLiteral("x")).toFloat();
        box.y = tracked.value(QStringLiteral("y")).toFloat();
        box.width = tracked.value(QStringLiteral("width")).toFloat();
        box.height = tracked.value(QStringLiteral("height")).toFloat();
        box.confidence = tracked.value(QStringLiteral("confidence")).toFloat();
        if (box.width > 0.0f && box.height > 0.0f) {
            overlay.hasTrackedBox = true;
            overlay.trackedBox = box;
        }
    }

    _videoBridge->publishVisionOverlay(overlay);
}

void VRBridgeController::_pollVisionSelection()
{
    if (!_videoBridge) {
        return;
    }
    VRVideoBridge::SelectionRequest request;
    if (!_videoBridge->takeSelectionRequest(&request)) {
        return;
    }

    BynCatchStatus* catchStatus = BynCatchStatus::instance();
    if (!catchStatus || !catchStatus->running() || catchStatus->tracking()) {
        qCWarning(VRBridgeControllerLog) << "Ignoring VR selection: catch is not accepting targets";
        return;
    }
    if (!(request.width > 0.0f) || !(request.height > 0.0f) ||
        request.x >= 1.0f || request.y >= 1.0f ||
        request.x + request.width <= 0.0f || request.y + request.height <= 0.0f) {
        qCWarning(VRBridgeControllerLog) << "Ignoring VR selection: invalid box";
        return;
    }

    const int frameWidth = catchStatus->frameWidth() > 0 ? catchStatus->frameWidth() : 640;
    const int frameHeight = catchStatus->frameHeight() > 0 ? catchStatus->frameHeight() : 480;
    const double marginX = std::max(2.0, frameWidth * 0.01) / frameWidth;
    const double marginY = std::max(2.0, frameHeight * 0.01) / frameHeight;
    const bool edge = request.x <= marginX || request.y <= marginY ||
        request.x + request.width >= 1.0 - marginX ||
        request.y + request.height >= 1.0 - marginY;
    if (edge) {
        qCWarning(VRBridgeControllerLog) << "Rejected VR selection: edge target box"
            << request.x << request.y << request.width << request.height;
        return;
    }

    if (!catchStatus->beginTracking(request.frameSequence, request.x, request.y,
                                    request.width, request.height)) {
        qCWarning(VRBridgeControllerLog) << "Failed to start tracking from VR selection"
            << request.frameSequence << request.x << request.y
            << request.width << request.height;
        return;
    }
    qCInfo(VRBridgeControllerLog) << "Started BYN tracking from VR selection seq"
        << request.frameSequence << "box" << request.x << request.y
        << request.width << request.height;
}

void VRBridgeController::_setLastError(const QString& error)
{
    if (_lastError == error) {
        return;
    }
    _lastError = error;
    emit lastErrorChanged();
}

void VRBridgeController::_setLocalState(const QString& state, const QString& message)
{
    if (_state == state && _message == message) {
        return;
    }
    _state = state;
    _message = message;
    emit statusChanged();
}

void VRBridgeController::_applyStatusObject(const QJsonObject& object)
{
    if (object.contains(QStringLiteral("state"))) {
        _state = object.value(QStringLiteral("state")).toString(_state);
    }
    if (object.contains(QStringLiteral("message"))) {
        _message = object.value(QStringLiteral("message")).toString();
    }
    if (object.contains(QStringLiteral("runtime"))) {
        _runtime = object.value(QStringLiteral("runtime")).toString();
    }
    if (object.contains(QStringLiteral("system"))) {
        _system = object.value(QStringLiteral("system")).toString();
    }
    if (object.contains(QStringLiteral("session"))) {
        _session = object.value(QStringLiteral("session")).toString();
    }
    if (object.contains(QStringLiteral("mavlink_link"))) {
        _mavlinkLink = object.value(QStringLiteral("mavlink_link")).toBool();
    }
    if (object.contains(QStringLiteral("mavlink_age_ms"))) {
        _mavlinkAgeMs = object.value(QStringLiteral("mavlink_age_ms")).toDouble(-1.0);
    }
    if (object.contains(QStringLiteral("video_state"))) {
        _videoState = object.value(QStringLiteral("video_state")).toString();
    }
    if (object.contains(QStringLiteral("fps"))) {
        _fps = object.value(QStringLiteral("fps")).toDouble();
    }
    if (object.contains(QStringLiteral("video_fps"))) {
        _videoFps = object.value(QStringLiteral("video_fps")).toDouble();
    }
    emit statusChanged();
}

QString VRBridgeController::statusSummary() const
{
    if (!processRunning()) {
        if (_state == QStringLiteral("error") || !_lastError.isEmpty()) {
            return tr("VR Error");
        }
        return tr("VR Off");
    }
    if (_state == QStringLiteral("running")) {
        return tr("VR Running");
    }
    if (_state == QStringLiteral("waiting-runtime")) {
        return tr("VR Waiting");
    }
    if (_state == QStringLiteral("starting") || _state == QStringLiteral("starting-session")) {
        return tr("VR Starting");
    }
    if (_state == QStringLiteral("stopping")) {
        return tr("VR Stopping");
    }
    if (_state == QStringLiteral("stopped")) {
        return tr("VR Stopped");
    }
    if (_state == QStringLiteral("error")) {
        return tr("VR Error");
    }
    return tr("VR");
}

bool VRBridgeController::_sendCommand(const QString& command, bool queueIfDisconnected)
{
    if (_socket.state() == QLocalSocket::ConnectedState) {
        const QByteArray line = command.toUtf8() + '\n';
        if (_socket.write(line) == line.size()) {
            _socket.flush();
            return true;
        }
        qCWarning(VRBridgeControllerLog) << "Failed to write control command" << command;
        return false;
    }
    if (queueIfDisconnected) {
        _pendingCommand = command;
        if (_process.state() != QProcess::NotRunning) {
            _startSocketRetryTimer();
        }
    }
    return false;
}

void VRBridgeController::_shutdownProcess()
{
    if (_shutdownRequested) {
        return;
    }
    _shutdownRequested = true;
    _visionTriggerTimer.stop();
    if (_process.state() == QProcess::NotRunning) {
        if (_videoBridge) {
            _videoBridge->stop();
        }
        return;
    }

    qCInfo(VRBridgeControllerLog) << "Shutting down VR companion";
    _sendCommand(QStringLiteral("quit"), false);
    if (!_process.waitForFinished(750)) {
        _process.terminate();
        if (!_process.waitForFinished(500)) {
            _process.kill();
            _process.waitForFinished(500);
        }
    }
    if (_videoBridge) {
        _videoBridge->stop();
    }
}

#else

Q_GLOBAL_STATIC(VRBridgeController, s_vrBridgeController)

VRBridgeController::VRBridgeController(QObject* parent)
    : QObject(parent)
{
}

VRBridgeController::~VRBridgeController() = default;

VRBridgeController* VRBridgeController::instance()
{
    return s_vrBridgeController();
}

VRBridgeController* VRBridgeController::create(QQmlEngine*, QJSEngine*)
{
    VRBridgeController* controller = instance();
    QJSEngine::setObjectOwnership(controller, QJSEngine::CppOwnership);
    return controller;
}

QString VRBridgeController::statusSummary() const
{
    return tr("VR Disabled");
}

void VRBridgeController::setExecutablePath(const QString&) {}
void VRBridgeController::setConfigPath(const QString&) {}
void VRBridgeController::setVideoSourceMode(const QString&) {}
void VRBridgeController::setVideoUri(const QString&) {}
void VRBridgeController::setVideoPipeline(const QString&) {}
void VRBridgeController::setAutoStartWivrn(bool) {}

void VRBridgeController::setVideoSourceSink(QObject*, QObject*) {}
void VRBridgeController::releaseVideoSourceSink(QObject*) {}

bool VRBridgeController::start()
{
    return false;
}

void VRBridgeController::stop() {}
void VRBridgeController::recenter() {}
void VRBridgeController::refreshStatus() {}
void VRBridgeController::refreshHostSettings() {}

void VRBridgeController::_onProcessStarted() {}
void VRBridgeController::_onProcessFinished(int, QProcess::ExitStatus) {}
void VRBridgeController::_onProcessErrorOccurred(QProcess::ProcessError) {}
void VRBridgeController::_onProcessReadyReadStandardOutput() {}
void VRBridgeController::_onProcessReadyReadStandardError() {}
void VRBridgeController::_onSocketConnected() {}
void VRBridgeController::_onSocketDisconnected() {}
void VRBridgeController::_onSocketReadyRead() {}
void VRBridgeController::_onSocketErrorOccurred(QLocalSocket::LocalSocketError) {}
void VRBridgeController::_tryConnectSocket() {}
void VRBridgeController::_pollStatus() {}
void VRBridgeController::_syncVisionOverlay() {}
void VRBridgeController::_pollVisionSelection() {}

#endif
