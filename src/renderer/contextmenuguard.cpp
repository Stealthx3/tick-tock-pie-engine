// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "contextmenuguard.h"

#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QPointer>
#include <QQuickWindow>
#include <QThread>

namespace
{
QPointer<ContextMenuGuard> s_guard;
} // namespace

void ContextMenuGuard::install()
{
    QCoreApplication *app = QCoreApplication::instance();
    if (!app) {
        return;
    }
    // The QML type loader can load the plugin on its own thread, and the
    // startup function then runs there. A filter can only be installed from
    // the application's thread: go there first (s_guard is only touched
    // there, so this needs no lock).
    if (QThread::currentThread() != app->thread()) {
        QMetaObject::invokeMethod(app, &ContextMenuGuard::install, Qt::QueuedConnection);
        return;
    }
    if (s_guard) {
        return;
    }
    // Lives with the application; the filter goes with it.
    s_guard = new ContextMenuGuard(app);
    app->installEventFilter(s_guard);
}

bool ContextMenuGuard::isInstalled()
{
    return !s_guard.isNull();
}

bool ContextMenuGuard::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::ContextMenu) {
        return false;
    }
    auto *window = qobject_cast<QQuickWindow *>(watched);
    if (window && !window->activeFocusItem() && static_cast<QContextMenuEvent *>(event)->pos().isNull()) {
        return true; // Qt would map a null active focus item.
    }
    return false;
}

// When the plugin library loads: Qt calls it at once when the application
// exists already (the usual case, a QML import; possibly on the type loader's
// thread, which install() handles), else from QCoreApplication's constructor.
static void installContextMenuGuard()
{
    ContextMenuGuard::install();
}
Q_COREAPP_STARTUP_FUNCTION(installContextMenuGuard)
