// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// One pie at a time, across the whole session (maintainer, 2026-12-01: "Only
// one pie should be able to be opened at a time"; rule 1.11: while a pie is
// open, all input goes to it until it is dismissed). Every host runs its own
// engine in its own process, so the rule lives here, where every host links
// it: the newest pie wins and any other closes at once, choosing nothing
// (CloseReason Dismissed; a control or reel open in its place closes with it).
//
// Across processes: while a pie is open its process owns the session bus name
// org.ticktock.ActivePie, requested with replacement allowed; a process that
// loses it (another pie took it) dismisses its pie. Within a process: the
// newest PieController wins over the others. Without a session bus only the
// in-process rule applies. Contract: docs/one-pie.md.

#pragma once

#include <QObject>
#include <QPointer>

class PieController;

class ActivePie : public QObject
{
    Q_OBJECT

public:
    /// The well-known name the open pie's process owns.
    static QString serviceName(); // "org.ticktock.ActivePie"

    /// `pie` opened: any other open pie, here or in another process, closes.
    static void claim(PieController *pie);
    /// `pie` closed (or went away): give the name back if it was the one.
    static void release(PieController *pie);

private:
    explicit ActivePie(QObject *parent);
    static ActivePie *self();
    void lost(const QString &service);
    /// Gives the name back (it is owned).
    void releaseName();

    QPointer<PieController> m_current;
    bool m_owned = false; ///< The bus gave this process the name (RequestName replied 1 or 4).
    int m_requestsPending = 0; ///< RequestName calls not answered yet.
    /// Releases of our own still to be echoed by NameLost: that echo must not
    /// close a pie this process opened again meanwhile.
    int m_releasesPending = 0;
};
