// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The remembered zoom: an accessibility setting (maintainer, 2026-12-01; see
// docs/decisions.md). Each pie and The Timepiece remember their own zoom, per
// device, under a stable key ("home", "window", "timepiece/clock", ...). The
// values live in the user's config folder, file `ticktockrc`, group
// `[Pie][Zoom]`, one entry per key. Every change is written at once; a change
// made in another process (another host, the settings page) arrives through
// KConfigWatcher. Nothing is ever reset except by reset() or resetAll().
// Contract and key list: docs/zoom.md.

#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <qqmlregistration.h>

#include <optional>

#include <KConfigGroup>
#include <KConfigWatcher>
#include <KSharedConfig>

class QQmlEngine;
class QJSEngine;

class RememberedZoom : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(qreal minimum READ minimum CONSTANT)
    Q_PROPERTY(qreal maximum READ maximum CONSTANT)
    /// One notch's factor (motion studies, "Pie zoom": 12% per notch, a guess).
    Q_PROPERTY(qreal step READ step CONSTANT)
    /// The zoom of a key with nothing stored: the theme's size.
    Q_PROPERTY(qreal defaultZoom READ defaultZoom CONSTANT)
    /// Every key that has a stored zoom, sorted (for the settings page).
    Q_PROPERTY(QStringList keys READ keys NOTIFY changed)
    /// Every key declared in ticktock-pie.kcfg (PieSettings, KConfigXT), in
    /// its order: the elements a settings page lists, set or not.
    Q_PROPERTY(QStringList declaredKeys READ declaredKeys CONSTANT)
    /// Grows on every change of any key, so a QML binding can depend on it:
    /// `RememberedZoom.revision, RememberedZoom.zoomFor("timepiece/clock")`.
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    /// The one instance of this process; every PieController and QML engine
    /// shares it.
    static RememberedZoom *instance();
    static RememberedZoom *create(QQmlEngine *, QJSEngine *);

    /// Where it is stored (docs/zoom.md).
    static QString configName(); // "ticktockrc"
    static QStringList groupPath(); // {"Pie", "Zoom"}

    /// The zoom for `key`, clamped to [minimum, maximum]; defaultZoom when
    /// nothing is stored for it, or for an empty key.
    Q_INVOKABLE qreal zoomFor(const QString &key) const;
    /// Whether `key` has a stored zoom.
    Q_INVOKABLE bool isSet(const QString &key) const;
    /// Stores `zoom` (clamped) for `key` and writes it at once. Ignored for an
    /// empty key or a value that is not a number.
    Q_INVOKABLE void setZoomFor(const QString &key, qreal zoom);
    /// Grows (positive) or shrinks the zoom for `key` by `notches` steps.
    /// A gesture: here at once, on disk once it rests (setZoomSoon()).
    Q_INVOKABLE void zoomBy(const QString &key, int notches);
    /// As setZoomFor(), for a zoom under way: this process sees it at once,
    /// and it is written once, writeDelayMs after the last one (or when the
    /// program quits), not on every notch.
    void setZoomSoon(const QString &key, qreal zoom);
    /// Writes what setZoomSoon() still holds back.
    void flush();
    /// Longer than the gap between two notches of a wheel, short enough that
    /// nothing is lost in practice. PLACEHOLDER.
    static constexpr int writeDelayMs = 250;
    /// Removes `key`'s zoom: it is back at defaultZoom.
    Q_INVOKABLE void reset(const QString &key);
    /// Removes every stored zoom.
    Q_INVOKABLE void resetAll();
    /// Rereads the file. Summons call it, so a value changed in another
    /// process is used even where no session D-Bus carries the notification.
    Q_INVOKABLE void reload();

    qreal minimum() const;
    qreal maximum() const;
    qreal step() const;
    qreal defaultZoom() const;
    QStringList keys() const;
    QStringList declaredKeys() const;
    int revision() const;

Q_SIGNALS:
    /// The zoom for `key` changed, here or in another process (also on reset).
    void zoomChanged(const QString &key);
    /// Any key changed, was added or was removed.
    void changed();

private:
    /// Reads the stored zooms from the config as it is now (no reparse).
    void readStored();
    // Private, so QML uses create() and every engine gets the one instance
    // (with a public default constructor QML would make one of its own).
    explicit RememberedZoom(QObject *parent);
    ~RememberedZoom() override;

    KConfigGroup group() const;
    /// Stores (zoom set) or removes (nullptr) `key`, syncs, and updates m_stored.
    void write(const QString &key, const double *zoom);
    void announce(const QStringList &changedKeys);
    /// A valid, different zoom for `key`, clamped; nothing otherwise.
    std::optional<double> newZoom(const QString &key, qreal zoom) const;

    KSharedConfigPtr m_config;
    KConfigWatcher::Ptr m_watcher;
    /// What the file holds, as read: not clamped, so a value is never
    /// rewritten behind the user's back.
    QHash<QString, double> m_stored;
    /// Set but not written yet; readStored() keeps them over the file's.
    QHash<QString, double> m_pending;
    QTimer m_writeTimer;
    int m_revision = 0;
};
