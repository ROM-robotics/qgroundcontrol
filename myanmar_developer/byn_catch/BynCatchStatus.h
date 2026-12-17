#pragma once

#include <QtCore/QObject>
#include <QtQmlIntegration/QtQmlIntegration>

class QQmlEngine;
class QJSEngine;

class BynCatchStatus : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool running READ running NOTIFY runningChanged)

public:
    explicit BynCatchStatus(QObject* parent = nullptr);

    static BynCatchStatus* instance();
    static BynCatchStatus* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    bool running() const { return _running; }
    void setRunning(bool running);

signals:
    void runningChanged();

private:
    bool _running = false;
};
