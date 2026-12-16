// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "animationspeed.h"
#include "rcfilewatch.h"

#include <QCoreApplication>
#include <QJSEngine>

#include <KConfigGroup>

namespace
{
AnimationSpeed *s_instance = nullptr;
} // namespace

AnimationSpeed *AnimationSpeed::instance()
{
    if (!s_instance) {
        s_instance = new AnimationSpeed(QCoreApplication::instance());
    }
    return s_instance;
}

AnimationSpeed *AnimationSpeed::create(QQmlEngine *, QJSEngine *)
{
    AnimationSpeed *a = instance();
    QJSEngine::setObjectOwnership(a, QJSEngine::CppOwnership); // shared by every engine
    return a;
}

std::optional<qreal> AnimationSpeed::factorOf(const QString &step)
{
    const QString s = step.trimmed().toLower();
    if (s == QLatin1String("off")) {
        return 0.0;
    }
    if (s == QLatin1String("faster")) {
        return 0.5;
    }
    if (s == QLatin1String("fast")) {
        return 2.0 / 3; // 1.5x the speed
    }
    if (s == QLatin1String("standard")) {
        return 1.0;
    }
    // "slow" is no longer offered: an old stored one is half speed.
    if (s == QLatin1String("slower") || s == QLatin1String("slow")) {
        return 2.0;
    }
    return std::nullopt;
}

QStringList AnimationSpeed::pieKeys()
{
    return {QStringLiteral("OpeningSpeed"),
            QStringLiteral("ClosingSpeed"),
            QStringLiteral("AimHighlightSpeed"),
            QStringLiteral("HubLabelSpeed"),
            QStringLiteral("SwapSpeed"),
            QStringLiteral("SubmenuSpeed"),
            QStringLiteral("ZoomSpeed")};
}

AnimationSpeed::AnimationSpeed(QObject *parent)
    : QObject(parent)
    , m_config(KSharedConfig::openConfig(QStringLiteral("ticktockrc"), KConfig::SimpleConfig))
{
    reload();
    m_watcher = KConfigWatcher::create(m_config);
    // The watcher has reparsed the shared config already: read it only
    // (audit PE-13: each notice used to reparse ticktockrc again).
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this] {
        readSettings();
    });
    // And the file itself: a notice can be lost (kwriteconfig6 --notify exits
    // before it is sent, tick-tock-table#119), and effects that run between
    // summons, such as the Table's lift, read these factors then.
    connect(new RcFileWatch(QStringLiteral("ticktockrc"), this), &RcFileWatch::changed, this, &AnimationSpeed::reload);
}

AnimationSpeed::~AnimationSpeed()
{
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

void AnimationSpeed::reload()
{
    m_config->reparseConfiguration();
    readSettings();
}

void AnimationSpeed::readSettings()
{
    // An unknown step reads as Standard (all) or as following AllEffects (one effect).
    const qreal all = factorOf(m_config->group(QStringLiteral("Animation")).readEntry("AllEffects", QString())).value_or(1.0);
    bool different = all != m_all;
    m_all = all;
    const KConfigGroup pie = m_config->group(QStringLiteral("Pie"));
    const QStringList keys = pieKeys();
    for (int i = 0; i < keys.size(); ++i) {
        const std::optional<qreal> f = factorOf(pie.readEntry(keys.at(i), QString()));
        different = different || f != m_effects[i];
        m_effects[i] = f;
    }
    const std::optional<qreal> controls = factorOf(m_config->group(QStringLiteral("Controls")).readEntry("ControlsSpeed", QString()));
    different = different || controls != m_controls;
    m_controls = controls;
    if (different) {
        Q_EMIT changed();
    }
}

qreal AnimationSpeed::effect(int i) const
{
    return m_effects[i].value_or(m_all);
}
qreal AnimationSpeed::allEffects() const
{
    return m_all;
}
qreal AnimationSpeed::opening() const
{
    return effect(0);
}
qreal AnimationSpeed::closing() const
{
    return effect(1);
}
qreal AnimationSpeed::aimHighlight() const
{
    return effect(2);
}
qreal AnimationSpeed::hubLabel() const
{
    return effect(3);
}
qreal AnimationSpeed::swap() const
{
    return effect(4);
}
qreal AnimationSpeed::submenu() const
{
    return effect(5);
}
qreal AnimationSpeed::zoom() const
{
    return effect(6);
}
qreal AnimationSpeed::controls() const
{
    return m_controls.value_or(m_all);
}
