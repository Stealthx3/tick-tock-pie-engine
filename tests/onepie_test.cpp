// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// One pie at a time (maintainer, 2026-12-01; src/renderer/activepie.h): the
// newest pie wins, in this process and across processes, and the pie it
// replaces closes at once (Dismissed), choosing nothing. Run under its own
// session bus (dbus-run-session). `--child` is the other process: it opens a
// pie, says "open", and reports how its pie closed.

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include <cstdio>
#include <memory>

using namespace Qt::StringLiterals;

namespace
{
const QString service = u"org.ticktock.ActivePie"_s;

// Two pies of one host, and a menu with a dial slice for the control case.
const char *qml = R"(
    import QtQuick
    import org.ticktock.pieengine
    QtObject {
        property PieController a: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
        property PieController b: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; controlsAvailable: true }
        function open(pie, json) { return pie.summonJson(json, 640, 400, PieController.NodeChain, false, false) }
        function openFan(pie, json) {
            return pie.summonFanJson(json, 640, 799, PieController.EdgeFan, 270, false, -1, PieController.NodeChain, false, false)
        }
    }
)";

QString menu()
{
    QFile f(QStringLiteral(EXAMPLE_MENU));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

const QString dialMenu = uR"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "s", "label": "Status", "items": [
    {"id": "vol", "label": "Volume", "control": {"type": "dial", "binding": "output-volume"}},
    {"id": "net", "label": "Network", "action": {"type": "t"}}]}})"_s;

QString owner()
{
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    return bus && bus->isServiceRegistered(service) ? bus->serviceOwner(service).value() : QString();
}
} // namespace

// Notes whether another pie was already open when a pie closed.
class OrderProbe : public QObject
{
    Q_OBJECT
public:
    explicit OrderProbe(QObject *other)
        : m_other(other)
    {
    }
    bool noted = false;
    bool otherWasOpen = false;
public Q_SLOTS:
    void note()
    {
        noted = true;
        otherWasOpen = m_other->property("open").toBool();
    }

private:
    QObject *m_other;
};

// Counts the changes and closes at which a pie did not say `rehearsed`.
class RehearsalProbe : public QObject
{
    Q_OBJECT
public:
    explicit RehearsalProbe(QObject *pie)
        : m_pie(pie)
    {
    }
    int calls = 0;
    int notRehearsed = 0;
public Q_SLOTS:
    void note()
    {
        ++calls;
        notRehearsed += m_pie->property("rehearsed").toBool() ? 0 : 1;
    }

private:
    QObject *m_pie;
};

class OnePieTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
        QQmlComponent component(&m_engine);
        component.setData(qml, QUrl(u"file:///onepie_test.qml"_s));
        m_root.reset(component.create());
        QVERIFY2(m_root, qPrintable(component.errorString()));
        m_a = m_root->property("a").value<QObject *>();
        m_b = m_root->property("b").value<QObject *>();
        QVERIFY(m_a && m_b);
    }

    void cleanup()
    {
        QMetaObject::invokeMethod(m_a, "dismiss");
        QMetaObject::invokeMethod(m_b, "dismiss");
        m_a->setProperty("rehearsal", false);
        m_b->setProperty("rehearsal", false);
    }

    // Two pies of one process: the newer one wins.
    void inOneProcess()
    {
        QSignalSpy closedA(m_a, SIGNAL(closed(CloseReason)));
        QSignalSpy activatedA(m_a, SIGNAL(activated(QStringList, QString, QVariantMap)));
        QVERIFY(open(m_a, menu()));
        QVERIFY(m_a->property("open").toBool());
        // A closes before B opens: a host sharing one surface between its
        // pies never has the old pie's close hide the new one.
        OrderProbe probe(m_b);
        const auto order = connect(m_a, SIGNAL(closed(CloseReason)), &probe, SLOT(note()));
        QVERIFY(open(m_b, menu()));
        disconnect(order);
        QVERIFY(probe.noted);
        QVERIFY(!probe.otherWasOpen);
        QVERIFY(m_b->property("open").toBool());
        QVERIFY(!m_a->property("open").toBool());
        QCOMPARE(closedA.size(), 1);
        QCOMPARE(closedA.at(0).at(0).toInt(), 2); // Dismissed
        QCOMPARE(activatedA.size(), 0);           // nothing ran
        // And back: A again closes B.
        QVERIFY(open(m_a, menu()));
        QVERIFY(!m_b->property("open").toBool());
        // The same pie summoned again stays open.
        QVERIFY(open(m_a, menu()));
        QVERIFY(m_a->property("open").toBool());
    }

    // A control open in the pie's place closes with it.
    void anOpenControlClosesWithItsPie()
    {
        QVERIFY(open(m_b, dialMenu));
        QMetaObject::invokeMethod(m_b, "step", Q_ARG(int, 1));
        QMetaObject::invokeMethod(m_b, "select");
        QVERIFY(m_b->property("controlActive").toBool());
        QSignalSpy closedB(m_b, SIGNAL(closed(CloseReason)));
        QVERIFY(open(m_a, menu()));
        QVERIFY(!m_b->property("open").toBool());
        QVERIFY(!m_b->property("controlActive").toBool());
        QCOMPARE(closedB.size(), 1);
        QCOMPARE(closedB.at(0).at(0).toInt(), 2);
    }

    // Open A here, open B in another process: A closes. Then A again: B closes.
    void acrossProcesses()
    {
        if (!QDBusConnection::sessionBus().isConnected()) {
            QSKIP("no session bus: run under dbus-run-session");
        }
        const QString me = QDBusConnection::sessionBus().baseService();
        QSignalSpy closedA(m_a, SIGNAL(closed(CloseReason)));
        QSignalSpy activatedA(m_a, SIGNAL(activated(QStringList, QString, QVariantMap)));
        QVERIFY(open(m_a, menu()));
        QTRY_COMPARE(owner(), me);

        QProcess child;
        child.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        child.start(QCoreApplication::applicationFilePath(), {u"--child"_s});
        QVERIFY(child.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(child.canReadLine(), 10000);
        QCOMPARE(child.readLine().trimmed(), QByteArray("open"));

        // A closed, choosing nothing; the child owns the name now.
        QTRY_VERIFY(!m_a->property("open").toBool());
        QCOMPARE(closedA.size(), 1);
        QCOMPARE(closedA.at(0).at(0).toInt(), 2);
        QCOMPARE(activatedA.size(), 0);
        QVERIFY(owner() != me && !owner().isEmpty());

        // A again: the child's pie closes the same way.
        QVERIFY(open(m_a, menu()));
        QTRY_VERIFY_WITH_TIMEOUT(child.canReadLine(), 10000);
        QCOMPARE(child.readLine().trimmed(), QByteArray("closed 2 activated 0"));
        QTRY_COMPARE(child.state(), QProcess::NotRunning); // it may have ended already
        QCOMPARE(child.exitCode(), 0);
        QTRY_COMPARE(owner(), me);
        QVERIFY(m_a->property("open").toBool());

        // Closing gives the name back.
        QMetaObject::invokeMethod(m_a, "dismiss");
        QTRY_VERIFY(owner().isEmpty());
    }

    // Audit PE-06: a pie that opens while another bus client holds the name
    // and allows no replacement is refused the name. It must not count the
    // name as its own: its release would then never be echoed, and the next
    // real takeover would be swallowed as that echo, leaving two pies open.
    void aRefusedNameLeavesNoStaleEcho()
    {
        if (!QDBusConnection::sessionBus().isConnected()) {
            QSKIP("no session bus: run under dbus-run-session");
        }
        const QString me = QDBusConnection::sessionBus().baseService();
        {
            QDBusConnection blocker = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"pe06-blocker"_s);
            QVERIFY(blocker.isConnected());
            QVERIFY(blocker.interface()->registerService(service, QDBusConnectionInterface::DontQueueService, QDBusConnectionInterface::DontAllowReplacement).isValid());
            QCOMPARE(owner(), blocker.baseService());
            QVERIFY(open(m_a, menu())); // refused the name: the pie still opens
            QTest::qWait(200);
            QCOMPARE(owner(), blocker.baseService());
            QMetaObject::invokeMethod(m_a, "dismiss");
            QTest::qWait(200);
            blocker.interface()->unregisterService(service);
            QDBusConnection::disconnectFromBus(u"pe06-blocker"_s);
        }
        QTRY_VERIFY(owner().isEmpty());

        QSignalSpy closedA(m_a, SIGNAL(closed(CloseReason)));
        QVERIFY(open(m_a, menu()));
        QTRY_COMPARE(owner(), me);
        QProcess child;
        child.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        child.start(QCoreApplication::applicationFilePath(), {u"--child"_s});
        QVERIFY(child.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(child.canReadLine(), 10000);
        QCOMPARE(child.readLine().trimmed(), QByteArray("open"));
        QTRY_VERIFY(!m_a->property("open").toBool()); // the takeover closed it
        QCOMPARE(closedA.size(), 1);
        // A again closes the child's pie, and the child ends.
        QVERIFY(open(m_a, menu()));
        QTRY_VERIFY_WITH_TIMEOUT(child.canReadLine(), 10000);
        QTRY_COMPARE(child.state(), QProcess::NotRunning);
        QMetaObject::invokeMethod(m_a, "dismiss");
        QTRY_VERIFY(owner().isEmpty());
    }

    // A pie closed before the bus answered its request still gives the
    // name back once the bus grants it.
    void openAndCloseAtOnceGivesTheNameBack()
    {
        if (!QDBusConnection::sessionBus().isConnected()) {
            QSKIP("no session bus: run under dbus-run-session");
        }
        QVERIFY(open(m_a, menu()));
        QMetaObject::invokeMethod(m_a, "dismiss");
        QTest::qWait(100);
        QTRY_VERIFY(owner().isEmpty());
        // And a pie opened right after still owns it.
        QVERIFY(open(m_a, menu()));
        QMetaObject::invokeMethod(m_a, "dismiss");
        QVERIFY(open(m_b, menu()));
        QTRY_COMPARE(owner(), QDBusConnection::sessionBus().baseService());
        QTest::qWait(100);
        QCOMPARE(owner(), QDBusConnection::sessionBus().baseService());
        QMetaObject::invokeMethod(m_b, "dismiss");
        QTRY_VERIFY(owner().isEmpty());
    }

    // A rehearsal (docs/one-pie.md, "Exceptions"): opened unseen before the
    // first real summon, it closes no pie of this process, and none closes it.
    void aRehearsalClosesNoPie()
    {
        QVERIFY(!m_b->property("rehearsal").toBool()); // off by default
        QSignalSpy closedA(m_a, SIGNAL(closed(CloseReason)));
        QSignalSpy closedB(m_b, SIGNAL(closed(CloseReason)));
        QVERIFY(open(m_a, menu()));
        m_b->setProperty("rehearsal", true);
        QVERIFY(!m_b->property("rehearsed").toBool()); // only from the next summon
        for (const char *how : {"open", "openFan"}) { // summon() and summonAnchored()
            closedB.clear();
            QVERIFY(open(m_b, menu(), how));
            QVERIFY(m_b->property("open").toBool());
            QVERIFY(m_b->property("rehearsed").toBool());
            QVERIFY(m_a->property("open").toBool());
            QVERIFY(open(m_a, menu())); // a real pie leaves the rehearsal alone
            QVERIFY(m_b->property("open").toBool());
            // It closes like any pie, and says so: hosts ask `rehearsed`.
            QMetaObject::invokeMethod(m_b, "dismiss");
            QCOMPARE(closedB.size(), 1);
            QCOMPARE(closedB.at(0).at(0).toInt(), 2); // Dismissed
            QVERIFY(m_b->property("rehearsed").toBool()); // until the next summon
            QVERIFY(m_a->property("open").toBool());
        }
        QCOMPARE(closedA.size(), 0);
        // For real again: the rule holds.
        m_b->setProperty("rehearsal", false);
        QVERIFY(open(m_b, menu()));
        QVERIFY(!m_b->property("rehearsed").toBool());
        QVERIFY(!m_a->property("open").toBool());
        QCOMPARE(closedA.size(), 1);
    }

    // `rehearsed` is set before the pie opens and still holds when it closes,
    // even where the host clears `rehearsal` first: a look is mute throughout.
    void rehearsedCoversTheWholePie()
    {
        m_a->setProperty("rehearsal", true);
        RehearsalProbe probe(m_a);
        connect(m_a, SIGNAL(changed()), &probe, SLOT(note()));
        connect(m_a, SIGNAL(closed(CloseReason)), &probe, SLOT(note()));
        QVERIFY(open(m_a, menu()));
        m_a->setProperty("rehearsal", false);
        QMetaObject::invokeMethod(m_a, "dismiss");
        QVERIFY(probe.calls >= 2);
        QCOMPARE(probe.notRehearsed, 0);
    }

    // The name on the bus: a rehearsal never owns it, whatever `rehearsal`
    // says by the time a pie closes or is summoned again.
    void aRehearsalNeverOwnsTheName()
    {
        if (!QDBusConnection::sessionBus().isConnected()) {
            QSKIP("no session bus: run under dbus-run-session");
        }
        const QString me = QDBusConnection::sessionBus().baseService();
        QTRY_VERIFY(owner().isEmpty());
        QDBusServiceWatcher watcher(service, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForRegistration);
        QSignalSpy taken(&watcher, &QDBusServiceWatcher::serviceRegistered);
        m_b->setProperty("rehearsal", true);
        for (const char *how : {"open", "openFan"}) {
            QVERIFY(open(m_b, menu(), how));
            QTest::qWait(200);
            QMetaObject::invokeMethod(m_b, "dismiss");
            QTest::qWait(100);
        }
        QCOMPARE(taken.size(), 0); // not even for a moment

        // Switched off while the rehearsal is open, beside a real pie: its
        // close does not release the name the real pie holds.
        QVERIFY(open(m_b, menu()));
        QVERIFY(open(m_a, menu()));
        QTRY_COMPARE(owner(), me);
        QTRY_COMPARE(taken.size(), 1); // the real one is seen: the watch works
        m_b->setProperty("rehearsal", false);
        QMetaObject::invokeMethod(m_b, "dismiss");
        QTest::qWait(200);
        QCOMPARE(owner(), me);
        QVERIFY(m_a->property("open").toBool());

        // Switched on while a real pie is open: its close still releases.
        m_a->setProperty("rehearsal", true);
        QVERIFY(!m_a->property("rehearsed").toBool());
        QMetaObject::invokeMethod(m_a, "dismiss");
        QTRY_VERIFY(owner().isEmpty());

        // Summoned again while open, the new value counts: a rehearsal
        // becomes the one pie, and a real pie gives the name back.
        QVERIFY(open(m_a, menu()));
        m_a->setProperty("rehearsal", false);
        QVERIFY(open(m_a, menu()));
        QTRY_COMPARE(owner(), me);
        m_a->setProperty("rehearsal", true);
        QVERIFY(open(m_a, menu()));
        QTRY_VERIFY(owner().isEmpty());
        QVERIFY(m_a->property("open").toBool());
    }

    // A pie open in another process outlives a rehearsal here, and closes at
    // the first real summon.
    void aRehearsalLeavesOtherProcessesAlone()
    {
        if (!QDBusConnection::sessionBus().isConnected()) {
            QSKIP("no session bus: run under dbus-run-session");
        }
        QProcess child;
        child.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        child.start(QCoreApplication::applicationFilePath(), {u"--child"_s});
        QVERIFY(child.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(child.canReadLine(), 10000);
        QCOMPARE(child.readLine().trimmed(), QByteArray("open"));
        QTRY_VERIFY(!owner().isEmpty());
        const QString other = owner();
        QVERIFY(other != QDBusConnection::sessionBus().baseService());

        m_a->setProperty("rehearsal", true);
        QVERIFY(open(m_a, menu()));
        QTest::qWait(300);
        QMetaObject::invokeMethod(m_a, "dismiss");
        QTest::qWait(300);
        QCOMPARE(owner(), other);
        QVERIFY(!child.canReadLine()); // its pie is still open
        QCOMPARE(child.state(), QProcess::Running);

        m_a->setProperty("rehearsal", false);
        QVERIFY(open(m_a, menu()));
        QTRY_VERIFY_WITH_TIMEOUT(child.canReadLine(), 10000);
        QCOMPARE(child.readLine().trimmed(), QByteArray("closed 2 activated 0"));
        QTRY_COMPARE(child.state(), QProcess::NotRunning);
    }

private:
    bool open(QObject *pie, const QString &json, const char *how = "open")
    {
        QVariant ok;
        QMetaObject::invokeMethod(m_root.get(), how, Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QVariant::fromValue(pie)), Q_ARG(QVariant, json));
        return ok.toBool();
    }

    QQmlEngine m_engine;
    std::unique_ptr<QObject> m_root;
    QObject *m_a = nullptr;
    QObject *m_b = nullptr;
};

// The other process: one pie, opened at once; reports how it closed.
static int child()
{
    QStandardPaths::setTestModeEnabled(true);
    QQmlEngine engine;
    engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    QQmlComponent component(&engine);
    component.setData(qml, QUrl(u"file:///onepie_child.qml"_s));
    std::unique_ptr<QObject> root(component.create());
    if (!root) {
        std::fprintf(stderr, "%s\n", qPrintable(component.errorString()));
        return 1;
    }
    QObject *pie = root->property("a").value<QObject *>();
    QSignalSpy activatedSpy(pie, SIGNAL(activated(QStringList, QString, QVariantMap)));
    QSignalSpy closed(pie, SIGNAL(closed(CloseReason)));
    QVariant ok;
    QMetaObject::invokeMethod(root.get(), "open", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QVariant::fromValue(pie)), Q_ARG(QVariant, menu()));
    if (!ok.toBool()) {
        return 1;
    }
    std::printf("open\n");
    std::fflush(stdout);
    if (!QTest::qWaitFor([&] { return !closed.isEmpty(); }, 15000)) {
        std::printf("timeout\n");
        return 1;
    }
    std::printf("closed %d activated %d\n", closed.at(0).at(0).toInt(), int(activatedSpy.size()));
    std::fflush(stdout);
    return 0;
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    if (argc > 1 && qstrcmp(argv[1], "--child") == 0) {
        return child();
    }
    OnePieTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "onepie_test.moc"
