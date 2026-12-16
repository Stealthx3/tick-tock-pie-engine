// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "rememberedzoom.h"
#include "contextmenuguard.h"
#include "rcfilewatch.h"
#include "ticktock-pie.h"

#include <QCoreApplication>
#include <QJSEngine>

#include <geometry.h>

#include <algorithm>
#include <cmath>

namespace
{
RememberedZoom *s_instance = nullptr;
const ticktock::pieengine::Metrics s_metrics;
constexpr double s_default = 1.0;

double clampZoom(double z)
{
    return std::clamp(z, s_metrics.minZoom, s_metrics.maxZoom);
}
} // namespace

RememberedZoom *RememberedZoom::instance()
{
    if (!s_instance) {
        s_instance = new RememberedZoom(QCoreApplication::instance());
    }
    return s_instance;
}

RememberedZoom *RememberedZoom::create(QQmlEngine *, QJSEngine *)
{
    ContextMenuGuard::install();
    RememberedZoom *z = instance();
    // Shared by every engine of the process: no engine may delete it.
    QJSEngine::setObjectOwnership(z, QJSEngine::CppOwnership);
    return z;
}

QString RememberedZoom::configName()
{
    return QStringLiteral("ticktockrc");
}
QStringList RememberedZoom::groupPath()
{
    return {QStringLiteral("Pie"), QStringLiteral("Zoom")};
}

RememberedZoom::RememberedZoom(QObject *parent)
    : QObject(parent)
    , m_config(KSharedConfig::openConfig(configName(), KConfig::SimpleConfig))
{
    reload();
    m_watcher = KConfigWatcher::create(m_config);
    // The watcher has reparsed the config already; reread our group and say
    // what changed. Any group: cheap, and it does not depend on how nested
    // group names are reported.
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this] {
        readStored(); // reparsed already (audit PE-13)
    });
    // A change with no KConfig notice (a file copied in, synced, edited by
    // hand, or a lost --notify) applies live too (audit LW-78).
    connect(new RcFileWatch(configName(), this), &RcFileWatch::changed, this, &RememberedZoom::reload);
    m_writeTimer.setSingleShot(true);
    m_writeTimer.setInterval(writeDelayMs);
    connect(&m_writeTimer, &QTimer::timeout, this, &RememberedZoom::flush);
    if (QCoreApplication *app = QCoreApplication::instance()) {
        connect(app, &QCoreApplication::aboutToQuit, this, &RememberedZoom::flush);
    }
}

RememberedZoom::~RememberedZoom()
{
    flush();
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

KConfigGroup RememberedZoom::group() const
{
    const QStringList path = groupPath();
    KConfigGroup g = m_config->group(path.first());
    for (qsizetype i = 1; i < path.size(); ++i) {
        g = g.group(path.at(i));
    }
    return g;
}

void RememberedZoom::reload()
{
    m_config->reparseConfiguration();
    readStored();
}

void RememberedZoom::readStored()
{
    const KConfigGroup g = group();
    QHash<QString, double> now;
    for (const QString &key : g.keyList()) {
        bool ok = false;
        const double z = g.readEntry(key, QString()).toDouble(&ok);
        // A value that is not a number is left in the file untouched and
        // reads as the default; it is never "repaired" behind the user's back.
        if (ok && std::isfinite(z)) {
            now.insert(key, z);
        }
    }
    for (auto it = m_pending.cbegin(); it != m_pending.cend(); ++it) {
        now.insert(it.key(), it.value()); // newer than the file
    }
    QStringList changedKeys;
    for (auto it = now.cbegin(); it != now.cend(); ++it) {
        if (!m_stored.contains(it.key()) || m_stored.value(it.key()) != it.value()) {
            changedKeys << it.key();
        }
    }
    for (auto it = m_stored.cbegin(); it != m_stored.cend(); ++it) {
        if (!now.contains(it.key())) {
            changedKeys << it.key();
        }
    }
    m_stored = now;
    announce(changedKeys);
}

void RememberedZoom::announce(const QStringList &changedKeys)
{
    if (changedKeys.isEmpty()) {
        return;
    }
    ++m_revision;
    for (const QString &key : changedKeys) {
        Q_EMIT zoomChanged(key);
    }
    Q_EMIT changed();
}

void RememberedZoom::write(const QString &key, const double *zoom)
{
    // Read what other processes wrote first, so their keys are kept.
    m_config->reparseConfiguration();
    KConfigGroup g = group();
    m_pending.remove(key); // replaced by this
    if (zoom) {
        // Notify: hosts in other processes pick it up through KConfigWatcher.
        g.writeEntry(key, *zoom, KConfig::Notify);
    } else {
        g.deleteEntry(key, KConfig::Notify);
    }
    // At once: an accessibility setting must survive a crash or a logout.
    m_config->sync();
    readStored(); // just reparsed and written: no third read (audit PE-13)
}

qreal RememberedZoom::zoomFor(const QString &key) const
{
    const auto it = m_stored.constFind(key);
    return it == m_stored.cend() ? s_default : clampZoom(*it);
}

bool RememberedZoom::isSet(const QString &key) const
{
    return m_stored.contains(key);
}

std::optional<double> RememberedZoom::newZoom(const QString &key, qreal zoom) const
{
    if (key.isEmpty() || !std::isfinite(zoom)) {
        return std::nullopt;
    }
    const double z = clampZoom(zoom);
    if (m_stored.contains(key) && m_stored.value(key) == z) {
        return std::nullopt;
    }
    return z;
}

void RememberedZoom::setZoomFor(const QString &key, qreal zoom)
{
    if (const auto z = newZoom(key, zoom)) {
        write(key, &*z);
    } else if (m_pending.contains(key)) {
        flush(); // the same value, asked to be written now
    }
}

void RememberedZoom::setZoomSoon(const QString &key, qreal zoom)
{
    if (const auto z = newZoom(key, zoom)) {
        m_pending.insert(key, *z);
        m_stored.insert(key, *z);
        m_writeTimer.start(); // again from the last notch
        announce({key});
    }
}

void RememberedZoom::flush()
{
    m_writeTimer.stop();
    if (m_pending.isEmpty()) {
        return;
    }
    // Read what other processes wrote first, so their keys are kept.
    m_config->reparseConfiguration();
    KConfigGroup g = group();
    for (auto it = m_pending.cbegin(); it != m_pending.cend(); ++it) {
        // Notify: hosts in other processes pick it up through KConfigWatcher.
        g.writeEntry(it.key(), it.value(), KConfig::Notify);
    }
    m_pending.clear();
    m_config->sync();
    readStored();
}

void RememberedZoom::zoomBy(const QString &key, int notches)
{
    setZoomSoon(key, zoomFor(key) * std::pow(s_metrics.zoomStep, notches));
}

void RememberedZoom::reset(const QString &key)
{
    if (!key.isEmpty() && (group().hasKey(key) || m_pending.contains(key))) {
        write(key, nullptr);
    }
}

void RememberedZoom::resetAll()
{
    const bool waiting = !m_pending.isEmpty();
    m_pending.clear();
    m_writeTimer.stop();
    m_config->reparseConfiguration();
    KConfigGroup g = group();
    const QStringList all = g.keyList();
    if (all.isEmpty()) {
        if (waiting) {
            readStored();
        }
        return;
    }
    for (const QString &key : all) {
        g.deleteEntry(key, KConfig::Notify);
    }
    m_config->sync();
    reload();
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
qreal RememberedZoom::defaultZoom() const
{
    return s_default;
}
QStringList RememberedZoom::keys() const
{
    QStringList k = m_stored.keys();
    k.sort();
    return k;
}
QStringList RememberedZoom::declaredKeys() const
{
    // PieSettings is the schema: the same file, group and entries.
    QStringList k;
    const auto items = PieSettings::self()->items();
    for (const KConfigSkeletonItem *item : items) {
        if (dynamic_cast<const KCoreConfigSkeleton::ItemDouble *>(item)) { // the zoom entries
            k << item->key();
        }
    }
    return k;
}
int RememberedZoom::revision() const
{
    return m_revision;
}
