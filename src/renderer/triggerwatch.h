// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The input event that summoned a pie, for rule 2.41 everywhere (the
// maintainer, 2026-12-10): any Shift+right-click opens that pie's classic
// list. Every host summons from the handler of the press (or its release)
// that it was given, so the engine watches its own process's pointer events
// and keeps the newest button press or release: its button and the modifiers
// the event itself carries (never a query of the keyboard, which a surface
// without keyboard focus cannot make on Wayland). A summon a moment later
// reads it; anything older, or a press of another button since, is not the
// trigger. Contract: docs/menu-model.md, "The List form".

#pragma once

#include <QElapsedTimer>
#include <QObject>

#include "statemachine.h"

class TriggerWatch : public QObject
{
    Q_OBJECT

public:
    /// How long after its event a summon still counts as triggered by it, in
    /// ms (PLACEHOLDER: hosts summon in the event's own handler, so ~0).
    static constexpr qint64 window = 300;

    /// Starts watching this process's events (once; needs a QCoreApplication).
    static void ensureWatching();
    /// The trigger of a summon made now: the newest button press or release,
    /// if it is recent enough.
    static ticktock::pieengine::SummonTrigger current();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit TriggerWatch(QObject *parent);
    static TriggerWatch *s_instance;
    bool m_secondary = false;
    bool m_shift = false;
    QElapsedTimer m_when;
};
