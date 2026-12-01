// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The remembered zoom (decision "Remember everywhere", 2026-12-01): one zoom
// per device for every pie and The Timepiece, kept in ticktockrc [Pie] Zoom.
// Every summon starts at it, zoomBy saves it, and a change written by another
// process arrives through KConfigWatcher. Driven through the built QML module,
// as hosts use it.

#include <QDBusConnection>
#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>

using namespace Qt::StringLiterals;

namespace
{
const QString configName = u"ticktockrc"_s;
double stored()
{
    KConfig config(configName, KConfig::SimpleConfig);
    return config.group(u"Pie"_s).readEntry("Zoom", -1.0);
}
bool near(double a, double b)
{
    return std::abs(a - b) < 1e-9;
}
} // namespace

class RememberedZoomTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Never the maintainer's own ticktockrc.
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u'/' + configName);

        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        m_menu = QString::fromUtf8(f.readAll());

        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
        QQmlComponent component(&m_engine);
        // Two pies of one host, as the home pie and a Timepiece fan.
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController a: PieController { screen: Qt.rect(0, 0, 1280, 800) }
                property PieController b: PieController { screen: Qt.rect(0, 0, 1280, 800) }
                property QtObject store: RememberedZoom
                function pie(json, which, zoom) {
                    return (which ? b : a).summonJson(json, 640, 400, PieController.NodeChain, false, false, zoom)
                }
                function fan(json, which, zoom) {
                    return (which ? b : a).summonFanJson(json, 640, 800, PieController.EdgeFan, 270, true, 40,
                                                        PieController.NodeChain, false, false, zoom)
                }
                function fanNoZoom(json) {
                    return b.summonFanJson(json, 640, 800, PieController.EdgeFan, 270, true, 40, PieController.NodeChain, false)
                }
                function ring(json, zoom) {
                    return a.summonRingJson(json, 600, 360, 80, 80, false, PieController.ChildRing, false, false, zoom)
                }
            }
        )", QUrl(u"file:///rememberedzoom_test.qml"_s));
        m_root.reset(component.create());
        QVERIFY2(m_root, qPrintable(component.errorString()));
        m_a = m_root->property("a").value<QObject *>();
        m_b = m_root->property("b").value<QObject *>();
        m_store = m_root->property("store").value<QObject *>();
        QVERIFY(m_a && m_b && m_store);
    }

    void init()
    {
        QMetaObject::invokeMethod(m_a, "dismiss");
        QMetaObject::invokeMethod(m_b, "dismiss");
        m_a->setProperty("rememberZoom", true);
        setStore(1.0);
        QMetaObject::invokeMethod(m_store, "flush");
    }

    void startsAtOneWithNothingStored()
    {
        QCOMPARE(zoom(m_store), 1.0);
        QCOMPARE(m_store->property("minimum").toReal(), 0.5);
        QCOMPARE(m_store->property("maximum").toReal(), 3.0);
        QCOMPARE(m_store->property("step").toReal(), 1.12);
        QVERIFY(m_a->property("rememberZoom").toBool());
    }

    // zoomBy in one pie is where the next summon of any pie starts, and it is
    // saved for other processes and the next session.
    void zoomByIsRememberedForTheNextSummon()
    {
        QVERIFY(call("pie", 0));
        QCOMPARE(zoom(m_a), 1.0);
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 2));
        const double grown = 1.12 * 1.12;
        QVERIFY(near(zoom(m_a), grown));
        QVERIFY(near(zoom(m_store), grown));
        QMetaObject::invokeMethod(m_a, "dismiss");

        QVERIFY(call("pie", 0));
        QVERIFY(near(zoom(m_a), grown));
        QMetaObject::invokeMethod(m_a, "dismiss");

        // The other pie, a fan as The Timepiece opens it, with no zoom given.
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(m_root.data(), "fanNoZoom", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, m_menu)));
        QVERIFY(ok.toBool());
        QVERIFY(near(zoom(m_b), grown));
        const QVariantMap level = m_b->property("levels").toList().first().toMap();
        QVERIFY(near(level.value(u"radius"_s).toReal(), 150 * grown));

        QMetaObject::invokeMethod(m_store, "flush");
        QVERIFY(near(stored(), grown));
    }

    // A burst of notches is one write, 250 ms after the last one.
    void notchesAreWrittenOnce()
    {
        QVERIFY(call("pie", 0));
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 1));
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 1));
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, -3));
        QVERIFY(!near(stored(), 1.0 / 1.12));
        QTRY_VERIFY(near(stored(), 1.0 / 1.12));
    }

    // An explicit zoom on a summon call opens at that size; zoomBy from there
    // is remembered as usual.
    void explicitZoomOnSummon()
    {
        QVERIFY(call("fan", 1, 2.0));
        QCOMPARE(zoom(m_b), 2.0);
        QCOMPARE(zoom(m_store), 1.0);
        QMetaObject::invokeMethod(m_b, "zoomBy", Q_ARG(int, -1));
        QVERIFY(near(zoom(m_store), 2.0 / 1.12));

        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(m_root.data(), "ring", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, m_menu), Q_ARG(QVariant, 0.75)));
        QVERIFY(ok.toBool());
        QCOMPARE(zoom(m_a), 0.75);
        QMetaObject::invokeMethod(m_a, "dismiss");
        QVERIFY(call("pie", 0, 9.0));
        QCOMPARE(zoom(m_a), 3.0); // clamped to the limits
    }

    // Limits: the remembered zoom stays within 0.5 to 3.0 (placeholders).
    void clampedToTheLimits()
    {
        setStore(10);
        QCOMPARE(zoom(m_store), 3.0);
        QMetaObject::invokeMethod(m_store, "zoomBy", Q_ARG(int, -100));
        QCOMPARE(zoom(m_store), 0.5);
        setStore(qQNaN());
        QCOMPARE(zoom(m_store), 0.5);
    }

    // rememberZoom off: nothing read, nothing written.
    void rememberZoomOff()
    {
        setStore(2.0);
        QSignalSpy spy(m_a, SIGNAL(rememberZoomChanged()));
        m_a->setProperty("rememberZoom", false);
        QCOMPARE(spy.size(), 1);
        QVERIFY(call("pie", 0));
        QCOMPARE(zoom(m_a), 1.0);
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 3));
        QCOMPARE(zoom(m_store), 2.0);
        // A summon over the open pie (home and context swapping) keeps its size.
        QVERIFY(call("pie", 0));
        QVERIFY(near(zoom(m_a), 1.12 * 1.12 * 1.12));
    }

    // Another process (here: its own KConfig, as another host writes it)
    // changes the zoom; this process picks it up through KConfigWatcher.
    void changeFromAnotherProcess()
    {
        if (!QDBusConnection::sessionBus().isConnected()) {
            QSKIP("KConfigWatcher needs a D-Bus session bus (ctest runs this under dbus-run-session where it exists)");
        }
        QSignalSpy changed(m_store, SIGNAL(zoomChanged()));
        KConfig other(configName, KConfig::SimpleConfig);
        other.group(u"Pie"_s).writeEntry("Zoom", 2.5, KConfig::Notify);
        QVERIFY(other.sync());
        QTRY_COMPARE(zoom(m_store), 2.5);
        QVERIFY(changed.size() >= 1);
        QVERIFY(call("pie", 0));
        QCOMPARE(zoom(m_a), 2.5);
    }

private:
    static double zoom(QObject *o)
    {
        return o->property("zoom").toReal();
    }
    void setStore(double z)
    {
        m_store->setProperty("zoom", z);
    }
    bool call(const char *fn, int which, double z = 0)
    {
        QVariant ok;
        if (!QMetaObject::invokeMethod(m_root.data(), fn, Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, m_menu), Q_ARG(QVariant, which), Q_ARG(QVariant, z))) {
            return false;
        }
        return ok.toBool();
    }

    QQmlEngine m_engine;
    QScopedPointer<QObject> m_root;
    QObject *m_a = nullptr;
    QObject *m_b = nullptr;
    QObject *m_store = nullptr;
    QString m_menu;
};

QTEST_MAIN(RememberedZoomTest)
#include "rememberedzoom_test.moc"
