// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// PieController::setItem(), done(error) and pendingPath, with a look drawn:
// the pie is not opened again, and the morph to a control is not held up.

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace
{
enum State { NoControl, Waiting, Ready, Settled };
const QString playing = uR"({"id":"music","label":"Music","control":{"type":"music"}})"_s;
const QString starts = uR"({"id":"music","label":"Music","description":"Open Elisa","action":{"type":"music.open","stays":true}})"_s;
const QString nothing = uR"({"id":"music","label":"Music","description":"No music app installed","enabled":false})"_s;
const QStringList music{u"music"_s};

/// A drawn item by name: what a Repeater made is no child in findChild()'s sense.
QQuickItem *drawnIn(QQuickItem *from, const QString &name)
{
    for (QQuickItem *c : from->childItems()) {
        if (c->objectName() == name) {
            return c;
        }
        if (QQuickItem *found = drawnIn(c, name)) {
            return found;
        }
    }
    return nullptr;
}
}

class LivePieTest : public QObject
{
    Q_OBJECT

    QQmlEngine m_engine;
    std::unique_ptr<QObject> m_window;
    QObject *m_pie = nullptr;

    void summon(const QString &slice)
    {
        const QString json = uR"({"format":"org.ticktock.menu","version":2,"menu":{"id":"pie","label":"Pie","items":[
            {"id":"one","label":"One","action":{"type":"run"}},%1,{"id":"two","label":"Two","action":{"type":"run"}}]}})"_s.arg(slice);
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(m_window.get(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json)));
        QVERIFY2(ok.toBool(), qPrintable(m_pie->property("lastError").toString()));
    }
    bool setItem(const QStringList &path, const QString &json)
    {
        bool ok = false;
        QMetaObject::invokeMethod(m_pie, "setItem", Q_RETURN_ARG(bool, ok), Q_ARG(QStringList, path), Q_ARG(QString, json));
        return ok;
    }
    void choose(int index) { QMetaObject::invokeMethod(m_pie, "chooseItem", Q_ARG(int, index)); }
    void call(const char *method) { QVERIFY(QMetaObject::invokeMethod(m_pie, method)); }
    QVariantMap slice(int index) const
    {
        return m_pie->property("levels").toList().constLast().toMap().value(u"slices"_s).toList().at(index).toMap();
    }
    int state() const { return m_pie->property("controlState").toInt(); }

private Q_SLOTS:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(u"pieengine|TypeError|ReferenceError"_s));
        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                id: root
                width: 800; height: 600; visible: true
                property alias pie: pie
                property alias view: view
                function summon(json) { return pie.summonJson(json, 400, 300, PieController.NodeChain, false) }
                PieController {
                    id: pie
                    screen: Qt.rect(0, 0, 800, 600)
                    rememberZoom: false
                    recordDims: false
                    controlsAvailable: true
                    controlMorph: true
                }
                PieView { id: view; anchors.fill: parent; controller: pie; motionScale: 1 }
            })", QUrl(u"qrc:/livepie"_s));
        m_window.reset(c.create());
        QVERIFY2(m_window, qPrintable(c.errorString()));
        m_pie = m_window->property("pie").value<QObject *>();
        QVERIFY(QTest::qWaitForWindowExposed(qobject_cast<QQuickWindow *>(m_window.get())));
    }

    void theOpeningDoesNotPlayAgain()
    {
        summon(nothing);
        auto *view = m_window->property("view").value<QQuickItem *>();
        QPointer<QQuickItem> level = drawnIn(view, u"level0"_s);
        QVERIFY(level);
        QTRY_COMPARE(level->opacity(), 1.0); // bloomed
        QPointer<QQuickItem> drawn = drawnIn(level, u"slice1"_s);
        QSignalSpy fade(level, &QQuickItem::opacityChanged);
        for (const QString &json : {starts, playing, nothing, starts}) {
            QVERIFY2(setItem(music, json), qPrintable(m_pie->property("lastError").toString()));
            QTest::qWait(60);
        }
        QVERIFY(level && drawn); // the same items, not new ones
        QCOMPARE(fade.count(), 0);
        QCOMPARE(slice(1).value(u"description"_s).toString(), u"Open Elisa"_s);
        QCOMPARE(drawn->property("enabled").toBool(), true);
    }

    // A dimmed slice that is chosen: nothing runs, the hub says what it is
    // and why, for a while (the maintainer, 2026-12-16).
    void aDimmedSliceSaysWhy()
    {
        const auto text = [this](const char *property) {
            return m_pie->property(property).toString();
        };
        QSignalSpy refused(m_pie, SIGNAL(sliceRefused(int)));
        QSignalSpy activated(m_pie, SIGNAL(activated(QStringList, QString, QVariantMap)));
        summon(nothing);
        QCOMPARE(m_pie->property("refusedIndex").toInt(), -1);
        QCOMPARE(text("hubLabel"), u"Pie"_s);
        choose(1);
        QCOMPARE(refused.size(), 1);
        QCOMPARE(refused.at(0).at(0).toInt(), 1);
        QCOMPARE(m_pie->property("refusedIndex").toInt(), 1);
        QCOMPARE(m_pie->property("aimedIndex").toInt(), -1);
        QCOMPARE(text("hubLabel"), u"Music"_s);
        QCOMPARE(text("hubDescription"), u"No music app installed"_s);
        QCOMPARE(text("hubAccessibleDescription"), u"Not available: No music app installed"_s);
        // Tried again: told again, and its time starts over.
        QTest::qWait(1400);
        choose(1);
        QCOMPARE(refused.size(), 2);
        QTest::qWait(1400);
        QCOMPARE(text("hubLabel"), u"Music"_s);
        QTRY_COMPARE_WITH_TIMEOUT(text("hubLabel"), u"Pie"_s, 2000);
        QCOMPARE(m_pie->property("refusedIndex").toInt(), -1);
        // It can be used now: the hub has nothing to excuse.
        choose(1);
        QVERIFY(setItem(music, starts));
        QCOMPARE(m_pie->property("refusedIndex").toInt(), -1);
        QCOMPARE(activated.size(), 0);
        QVERIFY(m_pie->property("open").toBool());

        // One that gives no reason.
        summon(uR"({"id":"music","label":"Music","enabled":false})"_s);
        choose(1);
        QCOMPARE(text("hubDescription"), u"Not available right now"_s);
        QCOMPARE(text("hubAccessibleDescription"), u"Not available right now"_s);
    }

    void whyItRefused()
    {
        QVERIFY(!setItem(music, playing));
        QCOMPARE(m_pie->property("lastError").toString(), u"no pie is open"_s);
        summon(playing);
        QVERIFY(!setItem({u"nobody"_s}, uR"({"id":"nobody","label":"N"})"_s));
        QCOMPARE(m_pie->property("lastError").toString(), u"no slice \"nobody\" in the open pie"_s);
        QVERIFY(!setItem(music, uR"({"id":"other","label":"N"})"_s));
        QCOMPARE(m_pie->property("lastError").toString(), u"music: the item has another id, \"other\""_s);
        QVERIFY(!setItem(music, uR"({"id":"music"})"_s));
        QCOMPARE(m_pie->property("lastError").toString(), u"music: no label"_s);
        QVERIFY(!setItem(music, u"{"_s));
        QVERIFY(!setItem({}, playing));
        QCOMPARE(slice(1).value(u"control"_s).toString(), u"music"_s);
    }

    void anActionThatStays()
    {
        summon(starts);
        QSignalSpy activated(m_pie, SIGNAL(activated(QStringList, QString, QVariantMap)));
        QSignalSpy closed(m_pie, SIGNAL(closed(CloseReason)));
        auto *look = m_window->property("view").value<QQuickItem *>()->property("lookItem").value<QQuickItem *>();
        QSignalSpy said(look, SIGNAL(announced(QString)));
        choose(1);
        QCOMPARE(activated.count(), 1);
        QCOMPARE(closed.count(), 0);
        QCOMPARE(m_pie->property("pendingPath").toStringList(), music);
        QVERIFY(slice(1).value(u"pending"_s).toBool() && slice(1).value(u"chosen"_s).toBool());
        QVERIFY(!slice(0).value(u"pending"_s).toBool());
        choose(0);
        QCOMPARE(activated.count(), 1);
        said.clear();
        QVERIFY(QMetaObject::invokeMethod(m_pie, "done", Q_ARG(QString, u"Elisa did not start"_s)));
        QVERIFY(m_pie->property("open").toBool());
        QVERIFY(m_pie->property("pendingPath").toStringList().isEmpty() && !slice(1).value(u"chosen"_s).toBool());
        QCOMPARE(m_pie->property("hubLabel").toString(), u"Music"_s);
        QCOMPARE(m_pie->property("hubDescription").toString(), u"Elisa did not start"_s);
        QCOMPARE(m_pie->property("actionError").toString(), u"Elisa did not start"_s);
        QTRY_VERIFY(said.count() > 0);
        QCOMPARE(said.constLast().constFirst().toString(), u"Music, Elisa did not start"_s);
        choose(1);
        QCOMPARE(activated.count(), 2);
        call("done"); // as controls call it, without an argument
        QCOMPARE(closed.count(), 1);
    }

    void aPulledSliceWaitsForTheEndOfTheEvent()
    {
        const QString off = uR"({"id":"music","label":"%1","control":{"type":"pull"},"action":{"type":"%1"}})"_s;
        summon(off.arg(u"Off"_s));
        QSignalSpy activated(m_pie, SIGNAL(activated(QStringList, QString, QVariantMap)));
        const auto pull = [this] {
            bool turned = false;
            QMetaObject::invokeMethod(m_pie, "setPullAngle", Q_RETURN_ARG(bool, turned), Q_ARG(int, 1), Q_ARG(qreal, 200));
            return turned;
        };
        QVERIFY(pull());
        QVERIFY(setItem(music, off.arg(u"Restart"_s)));
        QCOMPARE(slice(1).value(u"label"_s).toString(), u"Off"_s);
        call("endPull"); // cancelled
        QCOMPARE(slice(1).value(u"label"_s).toString(), u"Off"_s);
        QTRY_COMPARE(slice(1).value(u"label"_s).toString(), u"Restart"_s);
        // Confirmed, as tick-tock-controls does it: both in one event.
        QVERIFY(pull());
        QVERIFY(setItem(music, off.arg(u"Other"_s)));
        bool ran = false;
        call("endPull");
        QMetaObject::invokeMethod(m_pie, "confirmPull", Q_RETURN_ARG(bool, ran), Q_ARG(int, 1));
        QVERIFY(ran);
        QCOMPARE(activated.constLast().at(1).toString(), u"Restart"_s);
        QTest::qWait(20); // what was queued finds the pie closed
        QVERIFY(!m_pie->property("open").toBool());
    }

    void theRoomAControlAsksFor()
    {
        summon(playing);
        QSignalSpy room(m_pie, SIGNAL(controlRoomChanged()));
        const QRectF wants(-190, -320, 380, 490);
        m_pie->setProperty("controlRoom", wants);
        QCOMPARE(m_pie->property("controlRoom").toRectF(), QRectF()); // no control yet
        choose(1);
        QCOMPARE(m_pie->property("controlZoomKey").toString(), u"control/music"_s);
        QCOMPARE(m_pie->property("controlCenter").toPointF(), QPointF(400, 300));
        QSignalSpy levels(m_pie, SIGNAL(changed()));
        m_pie->setProperty("controlRoom", wants);
        QCOMPARE(m_pie->property("controlRoom").toRectF(), wants);
        QCOMPARE(m_pie->property("controlCenter").toPointF(), QPointF(400, 320));
        QCOMPARE(room.count(), 1);
        QCOMPARE(levels.count(), 0); // a move is the control's alone
        QCOMPARE(state(), Waiting); // and no step of the morph
        call("controlReady");
        call("back");
        QCOMPARE(m_pie->property("controlRoom").toRectF(), QRectF());
        QCOMPARE(room.count(), 2);
    }

    void theMorphIsNotHeldUp()
    {
        summon(playing);
        choose(1);
        QCOMPARE(state(), Waiting);
        // Its own slice changes, and another, while the control is made.
        QVERIFY(setItem(music, starts));
        QVERIFY(setItem({u"one"_s}, uR"({"id":"one","label":"Uno","action":{"type":"run"}})"_s));
        QCOMPARE(state(), Waiting); // the steps are the look's and the host's
        call("controlReady");
        QCOMPARE(state(), Ready);
        call("settleControl");
        QCOMPARE(state(), Settled);
        QVERIFY(setItem(music, nothing));
        QCOMPARE(state(), Settled);
        call("back");
        QCOMPARE(state(), NoControl);
        QCOMPARE(slice(1).value(u"description"_s).toString(), u"No music app installed"_s);
        // Back while it waited for the control to be ready.
        QVERIFY(setItem(music, playing));
        choose(1);
        QVERIFY(setItem(music, starts));
        call("back");
        QCOMPARE(state(), NoControl);
        // An action that stays is no control: no step of the morph.
        choose(1);
        QCOMPARE(m_pie->property("pendingPath").toStringList(), music);
        QCOMPARE(state(), NoControl);
        QVERIFY(setItem(music, playing));
        choose(1);
        QCOMPARE(state(), NoControl);
        call("dismiss");
        QCOMPARE(state(), NoControl);
    }
};

QTEST_MAIN(LivePieTest)
#include "livepie_test.moc"
