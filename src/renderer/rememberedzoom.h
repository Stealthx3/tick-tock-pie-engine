// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The remembered zoom: one zoom level per device, shared by every pie and The
// Timepiece (decision "Remember everywhere", 2026-12-01; decision log "Zoom").
// It is kept in the user's config folder, file `ticktockrc`, group `[Pie]`,
// key `Zoom`, so every host process on the device reads and writes the same
// value; a change made in another process arrives through KConfigWatcher.
// See docs/zoom.md.

#pragma once

#include <QObject>
#include <QTimer>
#include <qqmlregistration.h>

#include <KConfigWatcher>
#include <KSharedConfig>

class QQmlEngine;
class QJSEngine;

class RememberedZoom : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// The remembered zoom, clamped to [minimum, maximum]. Setting it saves it.
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY zoomChanged)
    Q_PROPERTY(qreal minimum READ minimum CONSTANT)
    Q_PROPERTY(qreal maximum READ maximum CONSTANT)
    /// One notch's factor (motion studies, "Pie zoom": 12% per notch, a guess).
    Q_PROPERTY(qreal step READ step CONSTANT)

public:
    /// The one instance of this process; every PieController and QML engine
    /// shares it.
    static RememberedZoom *instance();
    static RememberedZoom *create(QQmlEngine *, QJSEngine *);

    /// Where it is stored: the config file name and group (for tests and docs).
    static QString configName();
    static QString groupName();
    static QString keyName();

    qreal zoom() const;
    void setZoom(qreal zoom);
    qreal minimum() const;
    qreal maximum() const;
    qreal step() const;

    /// Grows (positive) or shrinks the remembered zoom by `notches` steps.
    Q_INVOKABLE void zoomBy(int notches);
    /// Writes a pending change now (it is otherwise written 250 ms after the
    /// last change, so a burst of wheel notches is one write).
    Q_INVOKABLE void flush();

Q_SIGNALS:
    void zoomChanged();

private:
    // Private, so QML uses create() and every engine gets the one instance
    // (with a public default constructor QML would make one of its own).
    explicit RememberedZoom(QObject *parent);
    ~RememberedZoom() override;

    void reload();
    void apply(qreal zoom);

    KSharedConfigPtr m_config;
    KConfigWatcher::Ptr m_watcher;
    QTimer m_save;
    qreal m_zoom = 1.0;
    bool m_dirty = false;
};
