// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "triggerwatch.h"

#include <QCoreApplication>
#include <QMouseEvent>

TriggerWatch *TriggerWatch::s_instance = nullptr;

TriggerWatch::TriggerWatch(QObject *parent)
    : QObject(parent)
{
}

void TriggerWatch::ensureWatching()
{
    if (s_instance) {
        return;
    }
    QCoreApplication *app = QCoreApplication::instance();
    if (!app) {
        return;
    }
    s_instance = new TriggerWatch(app);
    app->installEventFilter(s_instance);
}

ticktock::pieengine::SummonTrigger TriggerWatch::current()
{
    ensureWatching();
    if (!s_instance || !s_instance->m_when.isValid() || s_instance->m_when.elapsed() > window) {
        return {};
    }
    return {s_instance->m_secondary, s_instance->m_shift};
}

bool TriggerWatch::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick: {
        // The same event reaches the window and then each item it is offered
        // to; every copy says the same, so the newest is as good as the first.
        const auto *mouse = static_cast<QMouseEvent *>(event);
        m_secondary = mouse->button() == Qt::RightButton;
        m_shift = mouse->modifiers().testFlag(Qt::ShiftModifier);
        m_when.start();
        break;
    }
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}
