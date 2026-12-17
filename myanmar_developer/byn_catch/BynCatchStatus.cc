#include "BynCatchStatus.h"

#include <QtCore/QGlobalStatic>
#include <QtQml/QJSEngine>

Q_GLOBAL_STATIC(BynCatchStatus, s_bynCatchStatus)

BynCatchStatus::BynCatchStatus(QObject* parent)
    : QObject(parent)
{
}

BynCatchStatus* BynCatchStatus::instance()
{
    return s_bynCatchStatus();
}

BynCatchStatus* BynCatchStatus::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/)
{
    BynCatchStatus* status = instance();
    QJSEngine::setObjectOwnership(status, QJSEngine::CppOwnership);
    return status;
}

void BynCatchStatus::setRunning(bool running)
{
    if (_running == running) {
        return;
    }

    _running = running;
    emit runningChanged();
}
