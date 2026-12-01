// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "rememberedzoom.h"

#include <QCoreApplication>
#include <QJSEngine>

#include <KConfigGroup>

#include <geometry.h>

#include <algorithm>
#include <cmath>

namespace
{
RememberedZoom *s_instance = nullptr;
const ticktock::pieengine::Metrics s_metrics;
} // namespace

RememberedZoom *RememberedZoom::instance()
{
    if (!s_instance) {
        // Lives as long as the application, which flushes it on the way out.
        s_instance = new RememberedZoom(QCoreApplication::instance());
    }
    return s_instance;
}

RememberedZoom *RememberedZoom::create(QQmlEngine *, QJSEngine *)
{
    RememberedZoom *z = instance();
    // Shared by every engine of the process: no engine may delete it.
    QJSEngine::setObjectOwnership(z, QJSEngine::CppOwnership);
    return z;
}

QString RememberedZoom::configName()
{
    return QStringLiteral("ticktockrc");
}
QString RememberedZoom::groupName()
{
    return QStringLiteral("Pie");
}
QString RememberedZoom::keyName()
{
    return QStringLiteral("Zoom");
}

RememberedZoom::RememberedZoom(QObject *parent)
    : QObject(parent)
    , m_config(KSharedConfig::openConfig(configName(), KConfig::SimpleConfig))
{
    m_save.setSingleShot(true);
    m_save.setInterval(250);
    connect(&m_save, &QTimer::timeout, this, &RememberedZoom::flush);
    reload();
    m_watcher = KConfigWatcher::create(m_config);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group, const QByteArrayList &names) {
        if (group.name() != groupName() || !names.contains(keyName().toUtf8())) {
            return;
        }
        // A change of our own still waiting to be written wins: it is newer.
        if (!m_dirty) {
            reload();
        }
    });
}

RememberedZoom::~RememberedZoom()
{
    flush();
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

void RememberedZoom::reload()
{
    m_config->reparseConfiguration();
    const double stored = m_config->group(groupName()).readEntry(keyName(), 1.0);
    apply(std::isfinite(stored) ? stored : 1.0);
}

void RememberedZoom::apply(qreal zoom)
{
    const qreal z = std::clamp<qreal>(zoom, s_metrics.minZoom, s_metrics.maxZoom);
    if (qFuzzyCompare(z, m_zoom)) {
        return;
    }
    m_zoom = z;
    Q_EMIT zoomChanged();
}

qreal RememberedZoom::zoom() const
{
    return m_zoom;
}

void RememberedZoom::setZoom(qreal zoom)
{
    if (!std::isfinite(zoom)) {
        return;
    }
    const qreal before = m_zoom;
    apply(zoom);
    if (!qFuzzyCompare(before, m_zoom)) {
        m_dirty = true;
        m_save.start();
    }
}

void RememberedZoom::zoomBy(int notches)
{
    setZoom(m_zoom * std::pow(s_metrics.zoomStep, notches));
}

void RememberedZoom::flush()
{
    m_save.stop();
    if (!m_dirty) {
        return;
    }
    m_dirty = false;
    KConfigGroup group = m_config->group(groupName());
    // Notify: hosts in other processes pick it up through KConfigWatcher.
    group.writeEntry(keyName(), double(m_zoom), KConfig::Notify);
    m_config->sync();
}

qreal RememberedZoom::minimum() const
{
    return s_metrics.minZoom;
}
qreal RememberedZoom::maximum() const
{
    return s_metrics.maxZoom;
}
qreal RememberedZoom::step() const
{
    return s_metrics.zoomStep;
}
