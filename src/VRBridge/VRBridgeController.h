#pragma once

#include <QtCore/QObject>
#include <QtCore/QProcess>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtNetwork/QLocalSocket>
#include <QtQmlIntegration/QtQmlIntegration>

class QJSEngine;
class QQmlEngine;
class VRVideoBridge;

/// \brief Launches and controls the standalone meta-vr-qgcs OpenXR companion app.
///
/// QML singleton so the toolbar indicator and dialog share one process and
/// control socket. The external contract is documented in
/// meta_vr_qgcs/docs/qgc_bridge.md: `--qgc-managed` JSON status lines on stdout
/// plus a newline-delimited Unix control socket.
class VRBridgeController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool processRunning READ processRunning NOTIFY processRunningChanged)
    Q_PROPERTY(bool sessionRunning READ sessionRunning NOTIFY statusChanged)
    Q_PROPERTY(QString state READ state NOTIFY statusChanged)
    Q_PROPERTY(QString message READ message NOTIFY statusChanged)
    Q_PROPERTY(QString runtime READ runtime NOTIFY statusChanged)
    Q_PROPERTY(QString system READ system NOTIFY statusChanged)
    Q_PROPERTY(QString session READ session NOTIFY statusChanged)
    Q_PROPERTY(bool mavlinkLink READ mavlinkLink NOTIFY statusChanged)
    Q_PROPERTY(double mavlinkAgeMs READ mavlinkAgeMs NOTIFY statusChanged)
    Q_PROPERTY(QString videoState READ videoState NOTIFY statusChanged)
    Q_PROPERTY(double fps READ fps NOTIFY statusChanged)
    Q_PROPERTY(double videoFps READ videoFps NOTIFY statusChanged)
    Q_PROPERTY(QString statusSummary READ statusSummary NOTIFY statusChanged)
    Q_PROPERTY(QString executablePath READ executablePath WRITE setExecutablePath NOTIFY executablePathChanged)
    Q_PROPERTY(QString configPath READ configPath WRITE setConfigPath NOTIFY configPathChanged)
    Q_PROPERTY(QString videoSourceMode READ videoSourceMode WRITE setVideoSourceMode NOTIFY videoSourceModeChanged)
    Q_PROPERTY(QString videoShmPath READ videoShmPath CONSTANT)
    Q_PROPERTY(QString videoUri READ videoUri WRITE setVideoUri NOTIFY videoUriChanged)
    Q_PROPERTY(QString videoPipeline READ videoPipeline WRITE setVideoPipeline NOTIFY videoPipelineChanged)
    Q_PROPERTY(bool autoStartWivrn READ autoStartWivrn WRITE setAutoStartWivrn NOTIFY autoStartWivrnChanged)
    Q_PROPERTY(QString wivrnStatus READ wivrnStatus NOTIFY wivrnStatusChanged)
    Q_PROPERTY(QString controlSocketPath READ controlSocketPath CONSTANT)
    Q_PROPERTY(QString mavlinkListen READ mavlinkListen NOTIFY hostSettingsChanged)
    Q_PROPERTY(bool forwardingEnabled READ forwardingEnabled NOTIFY hostSettingsChanged)
    Q_PROPERTY(QString forwardingWarning READ forwardingWarning NOTIFY hostSettingsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit VRBridgeController(QObject* parent = nullptr);
    ~VRBridgeController() override;

    static VRBridgeController* instance();
    static VRBridgeController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool available() const
    {
#ifdef QGC_ENABLE_VR
        return true;
#else
        return false;
#endif
    }
    [[nodiscard]] bool processRunning() const
    {
        return _process.state() != QProcess::NotRunning;
    }
    [[nodiscard]] bool sessionRunning() const { return _state == QStringLiteral("running"); }
    [[nodiscard]] QString state() const { return _state; }
    [[nodiscard]] QString message() const { return _message; }
    [[nodiscard]] QString runtime() const { return _runtime; }
    [[nodiscard]] QString system() const { return _system; }
    [[nodiscard]] QString session() const { return _session; }
    [[nodiscard]] bool mavlinkLink() const { return _mavlinkLink; }
    [[nodiscard]] double mavlinkAgeMs() const { return _mavlinkAgeMs; }
    [[nodiscard]] QString videoState() const { return _videoState; }
    [[nodiscard]] double fps() const { return _fps; }
    [[nodiscard]] double videoFps() const { return _videoFps; }
    [[nodiscard]] QString statusSummary() const;
    [[nodiscard]] QString executablePath() const { return _executablePath; }
    [[nodiscard]] QString configPath() const { return _configPath; }
    [[nodiscard]] QString videoSourceMode() const { return _videoSourceMode; }
    [[nodiscard]] QString videoShmPath() const { return _videoShmPath; }
    [[nodiscard]] QString videoUri() const { return _videoUri; }
    [[nodiscard]] QString videoPipeline() const { return _videoPipeline; }
    [[nodiscard]] bool autoStartWivrn() const { return _autoStartWivrn; }
    [[nodiscard]] QString wivrnStatus() const { return _wivrnStatus; }
    [[nodiscard]] QString controlSocketPath() const { return _socketPath; }
    [[nodiscard]] QString mavlinkListen() const { return _mavlinkListen; }
    [[nodiscard]] bool forwardingEnabled() const { return _forwardingEnabled; }
    [[nodiscard]] QString forwardingWarning() const { return _forwardingWarning; }
    [[nodiscard]] QString lastError() const { return _lastError; }

    void setExecutablePath(const QString& path);
    void setConfigPath(const QString& path);
    void setVideoSourceMode(const QString& mode);
    void setVideoUri(const QString& uri);
    void setVideoPipeline(const QString& pipeline);
    void setAutoStartWivrn(bool enabled);

    /// QML video outputs register their active QVideoSink for the QGC Video View mode.
    Q_INVOKABLE void setVideoSourceSink(QObject* videoSink, QObject* owner);
    Q_INVOKABLE void releaseVideoSourceSink(QObject* owner);

    /// Starts the companion process if needed, then ensures the VR session runs.
    Q_INVOKABLE bool start();
    /// Ends the OpenXR session while keeping the companion process alive.
    Q_INVOKABLE void stop();
    /// Re-docks the world-locked video quad in front of the current head yaw.
    Q_INVOKABLE void recenter();
    /// Requests a fresh status line when the control socket is connected.
    Q_INVOKABLE void refreshStatus();
    /// Re-reads QGC's MAVLink forwarding facts for display.
    Q_INVOKABLE void refreshHostSettings();

signals:
    void processRunningChanged();
    void statusChanged();
    void executablePathChanged();
    void configPathChanged();
    void videoSourceModeChanged();
    void videoUriChanged();
    void videoPipelineChanged();
    void autoStartWivrnChanged();
    void wivrnStatusChanged();
    void hostSettingsChanged();
    void lastErrorChanged();

private slots:
    void _onProcessStarted();
    void _onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void _onProcessErrorOccurred(QProcess::ProcessError error);
    void _onProcessReadyReadStandardOutput();
    void _onProcessReadyReadStandardError();
    void _onSocketConnected();
    void _onSocketDisconnected();
    void _onSocketReadyRead();
    void _onSocketErrorOccurred(QLocalSocket::LocalSocketError socketError);
    void _tryConnectSocket();
    void _pollStatus();
    void _syncVisionOverlay();
    void _pollVisionSelection();

private:
    static QString _defaultExecutablePath();
    static QString _defaultConfigPath();
    static QString _defaultControlSocketPath();
    static QString _defaultVideoShmPath();
    static bool _parseHostPort(const QString& value, QString& host, int& port);
    static void _applyJsonStatus(const QJsonObject& object, QString& state, QString& message, QString& runtime,
                                 QString& system, QString& session, bool& mavlinkLink, double& mavlinkAgeMs,
                                 QString& videoState, double& fps, double& videoFps);

    void _loadSettings();
    void _saveSettings() const;
    void _resetStatus();
    void _setLastError(const QString& error);
    void _setLocalState(const QString& state, const QString& message);
    void _applyStatusObject(const QJsonObject& object);
    bool _sendCommand(const QString& command, bool queueIfDisconnected);
    void _connectSocketIfNeeded();
    void _startSocketRetryTimer();
    void _stopSocketTimers();
    void _readForwardingSettings(bool enableIfNeeded);
    void _appendProcessOutput(QProcess::ProcessChannel channel);
    void _shutdownProcess();
    void _ensureWivrnRunning();
    bool _isWivrnServerRunning() const;
    void _setWivrnStatus(const QString& status);
    QStringList _buildArguments(const QString& listenHostPort) const;

    VRVideoBridge* _videoBridge = nullptr;
    QProcess _process;
    QLocalSocket _socket;
    QTimer _socketRetryTimer;
    QTimer _statusPollTimer;
    QTimer _visionTriggerTimer;
    QString _stdoutBuffer;
    QString _socketBuffer;
    QString _stderrBuffer;
    QString _pendingCommand;
    QString _socketPath;

    QString _executablePath;
    QString _configPath;
    QString _videoSourceMode = QStringLiteral("qgc");
    QString _videoShmPath;
    QString _videoUri;
    QString _videoPipeline;
    bool _autoStartWivrn = true;
    QString _wivrnStatus;

    QString _state = QStringLiteral("stopped");
    QString _message;
    QString _runtime;
    QString _system;
    QString _session;
    bool _mavlinkLink = false;
    double _mavlinkAgeMs = -1.0;
    QString _videoState;
    double _fps = 0.0;
    double _videoFps = 0.0;
    QString _lastError;

    QString _mavlinkListen;
    bool _forwardingEnabled = false;
    QString _forwardingWarning;
    bool _shutdownRequested = false;
};
