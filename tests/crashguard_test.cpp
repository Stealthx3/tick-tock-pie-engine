// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The shared crash-loop guard (audit SH-C2): one file-name rule, a runtime
// directory even without XDG_RUNTIME_DIR, and 3 restarts within 60 s stop
// the auto-restart.

#include <crashguard.h>

#include <QTemporaryDir>
#include <QTest>

using namespace TickTock;

class CrashGuardTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void fileNameRule()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        qputenv("XDG_RUNTIME_DIR", dir.path().toUtf8());
        QCOMPARE(CrashGuard::crashFile(QStringLiteral("home")), dir.path() + QStringLiteral("/tick-tock/tick-tock-home.crashes"));
        QCOMPARE(CrashGuard::crashFile(QStringLiteral("notifications")), dir.path() + QStringLiteral("/tick-tock/tick-tock-notifications.crashes"));
        QCOMPARE(CrashGuard::crashFile(QStringLiteral("tick-tock-windows")), dir.path() + QStringLiteral("/tick-tock/tick-tock-windows.crashes"));
    }

    // Timepiece and windows built the path from XDG_RUNTIME_DIR alone: with
    // it unset they wrote to /tick-tock/. The guard falls back instead.
    void runtimeDirectoryFallback()
    {
        const QByteArray saved = qgetenv("XDG_RUNTIME_DIR");
        qunsetenv("XDG_RUNTIME_DIR");
        const QString file = CrashGuard::crashFile(QStringLiteral("home"));
        qputenv("XDG_RUNTIME_DIR", saved);
        QVERIFY2(!file.startsWith(QStringLiteral("/tick-tock/")), qPrintable(file));
        QVERIFY(file.endsWith(QStringLiteral("/tick-tock/tick-tock-home.crashes")));
        QVERIFY(QFileInfo(file).absolutePath().length() > QStringLiteral("/tick-tock").length());
    }

    void threeRestartsWithinAMinuteStayDown()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + QStringLiteral("/tick-tock/tick-tock-test.crashes");
        const qint64 t = 1'800'000'000;
        QVERIFY(CrashGuard::allowAutoRestart(file, t, false)); // a first start: nothing recorded
        QVERIFY(CrashGuard::allowAutoRestart(file, t + 1, true)); // restart 1
        QVERIFY(CrashGuard::allowAutoRestart(file, t + 10, true)); // restart 2
        QVERIFY(!CrashGuard::allowAutoRestart(file, t + 20, true)); // restart 3 within 60 s: stays down next time
        // A minute after the first restarts they have aged out.
        QVERIFY(CrashGuard::allowAutoRestart(file, t + 75, true));
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("1800000020\n1800000075\n")); // only the restarts still in the window
    }

    void unreadableLinesAndFutureTimesAreIgnored()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + QStringLiteral("/x.crashes");
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("garbage\n1800000050\n1800000055\n9999999999\n\n");
        f.close();
        QVERIFY(CrashGuard::allowAutoRestart(file, 1'800'000'060, false)); // two recorded: still allowed
        QVERIFY(!CrashGuard::allowAutoRestart(file, 1'800'000'061, true)); // the third
    }
};

QTEST_GUILESS_MAIN(CrashGuardTest)
#include "crashguard_test.moc"
