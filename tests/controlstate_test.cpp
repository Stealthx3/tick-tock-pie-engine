// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// PieController's controlState: the steps of the morph from a pie to the
// control opened from one of its slices (docs/looks.md, "The morph to a
// control"), and every way out of it.

#include <QQmlComponent>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace
{
enum State { NoControl, Waiting, Ready, Settled };
}

class ControlStateTest : public QObject
{
    Q_OBJECT

    QQmlEngine m_engine;
    std::unique_ptr<QObject> m_root;
    QObject *m_pie = nullptr;

    int state() const
    {
        return m_pie->property("controlState").toInt();
    }
    void call(const char *method)
    {
        QVERIFY(QMetaObject::invokeMethod(m_pie, method));
    }
    void choose(int index)
    {
        QVERIFY(QMetaObject::invokeMethod(m_pie, "chooseItem", Q_ARG(int, index)));
    }
    void summon(const char *which = "pie")
    {
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(m_root.get(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QString::fromLatin1(which))));
        QVERIFY2(ok.toBool(), qPrintable(m_pie->property("lastError").toString()));
    }

private Q_SLOTS:
    void init()
    {
        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Item {
                id: root
                property alias pie: pie
                // The state the first changed() with a control found, for a reader that only listens to it.
                property int seen: -1
                readonly property var leaf: i => ({ id: "l" + i, label: "Leaf " + i, action: { type: "none" } })
                readonly property var reel: ({ id: "all", label: "All apps", items: [...Array(20).keys()].map(i => leaf(i)) })
                readonly property var dial: ({ id: "volume", label: "Volume", control: { type: "dial", binding: "output-volume" } })
                function summon(which) {
                    const menu = which === "reel" ? reel : { id: "pie", label: "Pie", items: [dial, reel, leaf(1), leaf(2)] };
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: menu }), 640, 400,
                                          PieController.NodeChain, false, false, "", which === "list" ? "list" : "auto");
                }
                PieController {
                    id: pie
                    screen: Qt.rect(0, 0, 1280, 800)
                    rememberZoom: false
                    controlsAvailable: true
                    controlMorph: true
                    onChanged: if (root.seen < 0 && controlActive) root.seen = controlState
                }
            })", QUrl(u"qrc:/controlstate"_s));
        m_root.reset(c.create());
        QVERIFY2(m_root, qPrintable(c.errorString()));
        m_pie = m_root->property("pie").value<QObject *>();
        QVERIFY(m_pie);
    }

    void withoutAMorphAControlIsSettledAtOnce()
    {
        m_pie->setProperty("controlMorph", false);
        summon();
        QCOMPARE(state(), NoControl);
        choose(0);
        QCOMPARE(state(), Settled);
        call("back");
        QCOMPARE(state(), NoControl);
    }

    void itGoesThroughTheSteps()
    {
        summon();
        m_root->setProperty("seen", -1);
        QSignalSpy changed(m_pie, SIGNAL(changed()));
        QSignalSpy states(m_pie, SIGNAL(controlStateChanged()));
        choose(0);
        QCOMPARE(state(), Waiting);
        QCOMPARE(states.count(), 1);
        // A reader of changed() already finds it.
        QCOMPARE(m_root->property("seen").toInt(), Waiting);
        // What the look needs is in the levels: the pie, hidden, with its slice.
        const QVariantList levels = m_pie->property("levels").toList();
        QCOMPARE(levels.size(), 2);
        QVERIFY(levels.at(0).toMap().value(u"hidden"_s).toBool());
        QVERIFY(levels.at(0).toMap().value(u"slices"_s).toList().at(0).toMap().value(u"chosen"_s).toBool());
        QVERIFY(m_pie->property("controlRadius").toDouble() > 0);

        // The steps between are their own notice: nobody reads `levels` again.
        changed.clear();
        call("controlReady");
        QCOMPARE(state(), Ready);
        call("controlReady");
        call("settleControl");
        QCOMPARE(state(), Settled);
        call("settleControl");
        call("controlReady"); // too late: nothing
        QCOMPARE(state(), Settled);
        QCOMPARE(states.count(), 3);
        QCOMPARE(changed.count(), 0);
        // Using the control leaves it settled.
        QVERIFY(QMetaObject::invokeMethod(m_pie, "zoomBy", Q_ARG(int, 1)));
        QCOMPARE(state(), Settled);
    }

    void inputMaySettleItWhileWaiting()
    {
        summon();
        choose(1);
        QCOMPARE(state(), Waiting);
        call("settleControl");
        QCOMPARE(state(), Settled);
    }

    void leavingWhileWaitingLeavesNothingBehind_data()
    {
        QTest::addColumn<QString>("way");
        for (const char *way : {"back", "dismiss", "swapOut", "summon"}) {
            QTest::newRow(way) << QString::fromLatin1(way);
        }
    }
    void leavingWhileWaitingLeavesNothingBehind()
    {
        QFETCH(QString, way);
        summon();
        choose(0);
        QCOMPARE(state(), Waiting);
        if (way == u"summon") {
            summon();
        } else {
            call(way.toLatin1().constData());
        }
        QCOMPARE(state(), NoControl);
        QSignalSpy states(m_pie, SIGNAL(controlStateChanged()));
        call("controlReady"); // the control, late
        call("settleControl");
        QCOMPARE(state(), NoControl);
        QCOMPARE(states.count(), 0);
        // And the next one starts afresh.
        summon();
        choose(0);
        QCOMPARE(state(), Waiting);
    }

    void aControlNobodyMakesReadySettles()
    {
        summon();
        choose(0);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"the control was not ready within 3000 ms"_s));
        QTest::qWait(2000);
        QCOMPARE(state(), Waiting);
        QTRY_COMPARE_WITH_TIMEOUT(state(), Settled, 3000);
    }

    void onlyASliceOfADrawnPieMorphs()
    {
        summon("reel"); // the root itself
        QCOMPARE(state(), Settled);
        summon("list"); // a row
        choose(0);
        QVERIFY(m_pie->property("controlActive").toBool());
        QCOMPARE(state(), Settled);
    }
};

QTEST_MAIN(ControlStateTest)
#include "controlstate_test.moc"
