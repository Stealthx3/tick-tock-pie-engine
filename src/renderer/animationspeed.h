// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The animation speed setting, for the pie's own effects (shell settings
// list, "Animation speed"; themes#24 for the keys and the scale). Read only:
// the settings page writes it. Every factor multiplies the effect's Standard
// duration, today's feel: off 0 (instant), faster 0.5, fast 2/3, standard 1,
// slower 2. slow is no longer offered: an old stored one is half speed, 2.
//
// ~/.config/kdeglobals:
//   [KDE] AnimationDurationFactor=<n>  Plasma's global speed (1 standard, 0
//                                      instant, 2 twice as long); wins when set
// ~/.config/ticktockrc:
//   [Animation] AllEffects=<step>      every effect, when Plasma's key is unset
//                                      and MovedToPlasma is not true
//   [Animation] MovedToPlasma=true     set by tick-tock-themes once it copied
//                                      AllEffects over; AllEffects then ignored
//   [Pie] OpeningSpeed=<step>          one pie effect; absent follows AllEffects
//   [Controls] ControlsSpeed=<step>    flip switches; owned by tick-tock-controls
//
// Changes made elsewhere apply live (KConfigWatcher, and a watch on the file
// itself, so a lost notice changes nothing); summons also reread the file. PieView hands the factors to the look (docs/looks.md); a host that
// sets PieView.motionScale overrides them all (tests do). Contract:
// docs/animation-speed.md.

#pragma once

#include <QObject>
#include <QStringList>
#include <qqmlregistration.h>

#include <KConfigWatcher>
#include <KSharedConfig>

#include <optional>

class QQmlEngine;
class QJSEngine;

class AnimationSpeed : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// The all-effects factor: Plasma's AnimationDurationFactor, else the old
    /// [Animation] AllEffects (see the header), else 1.
    Q_PROPERTY(qreal allEffects READ allEffects NOTIFY changed)
    /// The pie's effects (shell settings list), each its [Pie] key or
    /// AllEffects: Pie opening, Pie closing, Aim highlight, Hub label, Home
    /// and context swap, Child rings and node chains, Pie zoom (and the change
    /// of form a zoom step can bring).
    Q_PROPERTY(qreal opening READ opening NOTIFY changed)
    Q_PROPERTY(qreal closing READ closing NOTIFY changed)
    Q_PROPERTY(qreal aimHighlight READ aimHighlight NOTIFY changed)
    Q_PROPERTY(qreal hubLabel READ hubLabel NOTIFY changed)
    Q_PROPERTY(qreal swap READ swap NOTIFY changed)
    Q_PROPERTY(qreal submenu READ submenu NOTIFY changed)
    Q_PROPERTY(qreal zoom READ zoom NOTIFY changed)
    /// The "Controls" effect (flip switches flipping, ...): [Controls]
    /// ControlsSpeed, which tick-tock-controls owns, or AllEffects. The pie
    /// draws flip slices itself, so it follows the same key.
    Q_PROPERTY(qreal controls READ controls NOTIFY changed)

public:
    static AnimationSpeed *instance();
    static AnimationSpeed *create(QQmlEngine *, QJSEngine *);

    /// The factor of a speed step ("off" ... "slower"); nothing for anything else.
    static std::optional<qreal> factorOf(const QString &step);
    /// The [Pie] keys, in the order of the properties above.
    static QStringList pieKeys();

    /// Rereads the file (summons do this, for sessions with no D-Bus).
    Q_INVOKABLE void reload();

    qreal allEffects() const;
    qreal opening() const;
    qreal closing() const;
    qreal aimHighlight() const;
    qreal hubLabel() const;
    qreal swap() const;
    qreal submenu() const;
    qreal zoom() const;
    qreal controls() const;

Q_SIGNALS:
    void changed();

private:
    /// Reads the settings from the config as it is now (no reparse).
    void readSettings();
    explicit AnimationSpeed(QObject *parent);
    ~AnimationSpeed() override;
    qreal effect(int i) const;

    KSharedConfigPtr m_config;
    KConfigWatcher::Ptr m_watcher;
    KSharedConfigPtr m_globals; ///< kdeglobals, read only
    KConfigWatcher::Ptr m_globalsWatcher;
    qreal m_all = 1;
    /// Per pie effect, in pieKeys() order; empty: follows AllEffects.
    std::optional<qreal> m_effects[7];
    std::optional<qreal> m_controls; ///< [Controls] ControlsSpeed; empty: AllEffects.
};
