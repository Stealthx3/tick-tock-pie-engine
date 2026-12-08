// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "rememberedzoom.h"
#include "contextmenuguard.h"
#include "ticktock-pie.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJSEngine>
#include <QStandardPaths>
#include <QTimer>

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
    watchFile();
}

RememberedZoom::~RememberedZoom()
{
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

void RememberedZoom::watchFile()
{
    // KConfigWatcher hears only writes made with KConfig::Notify. A file
    // copied in, synced from another machine or edited by hand changes
    // ticktockrc on disk with no notice: watch the file itself too (audit
    // LW-78). Editors and sync tools replace it atomically (a new file
    // renamed over the old), which drops it from the watch, so the folder is
    // watched as well and the file added again whenever it is back.
    m_filePath = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + configName();
    m_fileWatcher = new QFileSystemWatcher(this);
    m_fileDebounce = new QTimer(this);
    m_fileDebounce->setSingleShot(true);
    m_fileDebounce->setInterval(50); // a save often comes as several events
    connect(m_fileDebounce, &QTimer::timeout, this, &RememberedZoom::fileTouched);
    connect(m_fileWatcher, &QFileSystemWatcher::fileChanged, m_fileDebounce, qOverload<>(&QTimer::start));
    connect(m_fileWatcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        // The config folder changes all the time; only our file counts.
        if (fileStamp() != m_fileStamp) {
            m_fileDebounce->start();
        }
    });
    const QString dir = QFileInfo(m_filePath).absolutePath();
    QDir().mkpath(dir);
    m_fileWatcher->addPath(dir);
    rearmFile();
}

QString RememberedZoom::fileStamp() const
{
    const QFileInfo info(m_filePath);
    return info.exists() ? QString::number(info.lastModified().toMSecsSinceEpoch()) + QLatin1Char('/') + QString::number(info.size())
                         + QLatin1Char('/') + QString::number(info.fileTime(QFileDevice::FileMetadataChangeTime).toMSecsSinceEpoch())
                         : QString();
}

void RememberedZoom::rearmFile()
{
    m_fileStamp = fileStamp();
    if (QFileInfo::exists(m_filePath) && !m_fileWatcher->files().contains(m_filePath)) {
        m_fileWatcher->addPath(m_filePath);
    }
}

void RememberedZoom::fileTouched()
{
    rearmFile();
    reload(); // reparse: nothing else has read it; reload() says what changed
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

void RememberedZoom::setZoomFor(const QString &key, qreal zoom)
{
    if (key.isEmpty() || !std::isfinite(zoom)) {
        return;
    }
    const double z = clampZoom(zoom);
    if (m_stored.contains(key) && m_stored.value(key) == z) {
        return;
    }
    write(key, &z);
}

void RememberedZoom::zoomBy(const QString &key, int notches)
{
    setZoomFor(key, zoomFor(key) * std::pow(s_metrics.zoomStep, notches));
}

void RememberedZoom::reset(const QString &key)
{
    if (!key.isEmpty() && group().hasKey(key)) {
        write(key, nullptr);
    }
}

void RememberedZoom::resetAll()
{
    m_config->reparseConfiguration();
    KConfigGroup g = group();
    const QStringList all = g.keyList();
    if (all.isEmpty()) {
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
