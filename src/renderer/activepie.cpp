// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "activepie.h"
#include "piecontroller.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace
{
// D-Bus RequestName flags: allow replacement, replace existing, do not queue.
constexpr uint AllowReplacement = 0x1;
constexpr uint ReplaceExisting = 0x2;
constexpr uint DoNotQueue = 0x4;

QDBusConnectionInterface *bus()
{
    QDBusConnection connection = QDBusConnection::sessionBus();
    return connection.isConnected() ? connection.interface() : nullptr;
}
} // namespace

QString ActivePie::serviceName()
{
    return QStringLiteral("org.ticktock.ActivePie");
}

ActivePie::ActivePie(QObject *parent)
    : QObject(parent)
{
    if (QDBusConnectionInterface *b = bus()) {
        // Emitted when another process takes the name (NameLost).
        connect(b, &QDBusConnectionInterface::serviceUnregistered, this, &ActivePie::lost);
    }
}

ActivePie *ActivePie::self()
{
    static QPointer<ActivePie> instance;
    if (!instance) {
        instance = new ActivePie(QCoreApplication::instance());
    }
    return instance;
}

void ActivePie::claim(PieController *pie)
{
    ActivePie *a = self();
    if (a->m_current && a->m_current != pie) {
        // Another pie of this process: it closes first, choosing nothing.
        QPointer<PieController> previous = a->m_current;
        a->m_current = nullptr;
        previous->dismiss();
    }
    a->m_current = pie;
    if (QDBusConnectionInterface *b = bus()) {
        // Asynchronous: a summon never waits on the bus. The bus daemon
        // orders the requests, so the newest pie always ends up owning it.
        // The name counts as ours only once the bus says so: a request that
        // is refused (a bus policy, an owner that allows no replacement)
        // must not be released later, or the release's missing echo would
        // swallow the next real takeover (audit PE-06).
        ++a->m_requestsPending;
        auto *watcher = new QDBusPendingCallWatcher(b->asyncCall(QStringLiteral("RequestName"), serviceName(), AllowReplacement | ReplaceExisting | DoNotQueue), a);
        connect(watcher, &QDBusPendingCallWatcher::finished, a, [a](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            --a->m_requestsPending;
            const QDBusPendingReply<uint> reply = *w;
            // 1: primary owner; 4: already the owner.
            if (!reply.isError() && (reply.value() == 1 || reply.value() == 4)) {
                a->m_owned = true;
                if (!a->m_current && a->m_requestsPending == 0) {
                    a->releaseName(); // the pie closed before the bus answered
                }
            }
        });
    }
}

void ActivePie::releaseName()
{
    m_owned = false;
    QDBusConnectionInterface *b = bus();
    if (!b) {
        return;
    }
    // Counted now, since the bus may send NameLost before the reply; taken
    // back when the reply says nothing was released (no echo will come).
    ++m_releasesPending;
    auto *watcher = new QDBusPendingCallWatcher(b->asyncCall(QStringLiteral("ReleaseName"), serviceName()), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<uint> reply = *w;
        if ((reply.isError() || reply.value() != 1) && m_releasesPending > 0) { // 1: released
            --m_releasesPending;
        }
    });
}

void ActivePie::release(PieController *pie)
{
    ActivePie *a = self();
    if (a->m_current != pie) {
        return; // already replaced; the name is someone else's business now
    }
    a->m_current = nullptr;
    if (a->m_owned) {
        a->releaseName();
    }
    // Still asked for: released when the bus grants it (claim()).
}

void ActivePie::lost(const QString &service)
{
    if (service != serviceName()) {
        return;
    }
    if (m_releasesPending > 0) {
        --m_releasesPending; // the echo of our own release
        return;
    }
    m_owned = false;
    // Another process opened a pie: ours closes at once, choosing nothing.
    if (QPointer<PieController> current = m_current) {
        m_current = nullptr;
        current->dismiss();
    }
}
