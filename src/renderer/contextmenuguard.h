// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Keeps every Qt Quick window of a Tick-Tock process alive through a Qt bug.
// Qt 6.11 and 6.12 take a context-menu event whose position is null (a mouse
// one at exactly (0, 0) is) for a keyboard one, and map the window's active
// focus item, which can be null (QQuickDeliveryAgentPrivate::contextMenuTargets,
// qquickdeliveryagent.cpp; fixed on Qt's dev branch, where the event's reason
// decides). A right-press on the screen's top-left pixel crashed plasmashell
// on 2026-11-30 (SIGSEGV in QQuickItem::mapToScene; tick-tock-table#25).
//
// One application-wide event filter, installed when the org.ticktock.pieengine
// plugin loads (and by PieController and RememberedZoom, in case a static
// build drops the startup hook), swallows exactly the events that would crash:
// QEvent::ContextMenu sent to a QQuickWindow with a null position and no
// active focus item. Every other event passes untouched. Tick-Tock's pies open
// from the press itself (tick-tock-input), never from context-menu events, so
// nothing is lost. Remove it once the supported Qt range has the fix.

#pragma once

#include <QObject>

class ContextMenuGuard : public QObject
{
    Q_OBJECT

public:
    /// Installs the guard on the application, once. Safe to call any number
    /// of times; does nothing before a QCoreApplication exists.
    static void install();
    /// Whether the guard is installed in this process.
    static bool isInstalled();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    using QObject::QObject;
};
