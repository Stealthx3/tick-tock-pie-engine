// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The shared KCrash crash-loop guard (integration decision of 2026-12-06,
// Phase 7.2; one helper for every Tick-Tock program, audit SH-C2). KCrash
// restarts a crash loop forever, so each run that KCrash restarted records its
// start time in $XDG_RUNTIME_DIR/tick-tock/tick-tock-<app>.crashes, and when
// 3 restarts fall within 60 s the run starts without KCrash's AutoRestart
// flag: the next crash stays down (DrKonqi still reports). The file lives in
// the runtime directory, so it survives a restart but not a logout.
//
// Header only, Qt Core only (no KCrash here: the program sets the flag):
//
//     KCrash::initialize();
//     if (TickTock::CrashGuard::allowAutoRestart(u"home"_s)) {
//         KCrash::setFlags(KCrash::AutoRestart);
//     }
//
// Adapted from tick-tock-home-search's crashguard.h, the cleanest of the five.

#pragma once

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QStandardPaths>
#include <QString>
#include <QTextStream>
#include <QtGlobal>

namespace TickTock::CrashGuard
{
/// Restarts allowed within `windowSecs` before a run stops arming AutoRestart.
inline constexpr int defaultMaxRestarts = 3;
inline constexpr int defaultWindowSecs = 60;

/// The one file-name rule: `tick-tock-<app>.crashes` in `tick-tock/` under
/// the runtime directory. `app` is the program's short name ("home",
/// "notifications"); a name that already starts with "tick-tock-" is used as
/// it is. The runtime directory is $XDG_RUNTIME_DIR; where that is unset or
/// empty, Qt's runtime location (/run/user/<uid>, or a private directory it
/// makes under the temporary folder), so the guard never writes to "/tick-tock".
inline QString crashFile(const QString &app)
{
    const QString prefix = QStringLiteral("tick-tock-");
    const QString name = (app.startsWith(prefix) ? app : prefix + app) + QStringLiteral(".crashes");
    QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty()) {
        runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    }
    if (runtime.isEmpty()) {
        runtime = QDir::tempPath();
    }
    return runtime + QStringLiteral("/tick-tock/") + name;
}

/// Whether this run may arm KCrash's AutoRestart. `restarted` is true when
/// KCrash started this run (KCRASH_AUTO_RESTARTED is set); then `nowSecs`
/// joins the restart times in `file`, which keeps only those within the last
/// `windowSecs`. False once `maxRestarts` restarts fall in the window.
inline bool allowAutoRestart(const QString &file, qint64 nowSecs, bool restarted, int maxRestarts = defaultMaxRestarts, int windowSecs = defaultWindowSecs)
{
    QList<qint64> times;
    if (QFile f(file); f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&f);
        while (!in.atEnd()) {
            bool ok = false;
            const qint64 t = in.readLine().trimmed().toLongLong(&ok);
            if (ok && t > nowSecs - windowSecs && t <= nowSecs) {
                times.append(t);
            }
        }
    }
    if (restarted) {
        times.append(nowSecs);
    }
    QDir().mkpath(QFileInfo(file).absolutePath());
    if (QFile f(file); f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream out(&f);
        for (qint64 t : std::as_const(times)) {
            out << t << '\n';
        }
    }
    return int(times.size()) < maxRestarts;
}

/// The usual call: the guard for program `app` (crashFile()), now, restarted
/// when KCRASH_AUTO_RESTARTED is set.
inline bool allowAutoRestart(const QString &app)
{
    return allowAutoRestart(crashFile(app), QDateTime::currentSecsSinceEpoch(), qEnvironmentVariableIsSet("KCRASH_AUTO_RESTARTED"));
}
} // namespace TickTock::CrashGuard
