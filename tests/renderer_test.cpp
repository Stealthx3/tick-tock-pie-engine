// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The renderer module loads, PieView draws what the controller lays out, and
// the controller turns intents into activated() with the item's action.

#include <QFile>
#include <functional>
#include <QQmlComponent>
#include <QAccessible>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QGuiApplication>
#include <QKeySequence>
#include <QScreen>
#include <QImage>
#include <QTemporaryDir>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstdlib>

// Items of the visual tree by object name (Repeater delegates are not
// QObject children of the look, so findChildren misses them).
static QList<QQuickItem *> itemsNamed(QQuickItem *item, const QString &name)
{
    QList<QQuickItem *> found;
    if (item->objectName() == name) {
        found << item;
    }
    for (QQuickItem *child : item->childItems()) {
        found << itemsNamed(child, name);
    }
    return found;
}

class RendererTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Pies remember their zoom in ticktockrc: never the maintainer's own.
        QStandardPaths::setTestModeEnabled(true);
        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    }

    void pieViewDrawsTheWindowList()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json, x, y) { return pie.summonJson(json, x, y, PieController.NodeChain, false, false) }
                // A host that opens home from the hub (homeEnabled, audit LW-14).
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); onHomeRequested: (x, y) => {} }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QVERIFY(pie);

        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QString::fromUtf8(f.readAll())),
                                          Q_ARG(QVariant, 640), Q_ARG(QVariant, 400)));
        QVERIFY(ok.toBool());
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Windows"));
        // Over the hub (artbook plate hub-home): it reads "Home", with no line
        // of metadata, and says so to screen readers.
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 642 + 300), Q_ARG(qreal, 398)); // out of the hub once
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 642), Q_ARG(qreal, 398));
        QVERIFY(pie->property("hubAimed").toBool());
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Home"));
        QCOMPARE(pie->property("hubIcon").toString(), QStringLiteral("go-home"));
        QCOMPARE(pie->property("hubDescription").toString(), QString());
        QCOMPARE(pie->property("hubAccessibleDescription").toString(), QString());
        QCOMPARE(pie->property("levels").toList().size(), 1);
        // A whole pie: the hub text at the hub's centre.
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("hubTextX")).toReal(), 640.0);
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("hubTextY")).toReal(), 400.0);

        // Aim at slice 1 (Photos), 3 slices: 120 degrees, so to the lower right.
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640 + 300), Q_ARG(qreal, 400 + 170));
        QCOMPARE(pie->property("aimedIndex").toInt(), 1);
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Photos"));

        // TICKTOCK_RENDERER_SNAPSHOT=<file.png> saves what the view drew, to look at.
        if (const QByteArray out = qgetenv("TICKTOCK_RENDERER_SNAPSHOT"); !out.isEmpty()) {
            auto *window = qobject_cast<QQuickWindow *>(root.data());
            QVERIFY(QTest::qWaitForWindowExposed(window));
            QTest::qWait(100);
            QVERIFY(window->grabWindow().save(QString::fromLocal8Bit(out)));
        }

        // A live description (setDescription, shaped like setChecked): the
        // hub and the slice map show it at once.
        bool described = false;
        QVERIFY(QMetaObject::invokeMethod(pie, "setDescription", Q_RETURN_ARG(bool, described),
                                          Q_ARG(QStringList, QStringList{QStringLiteral("window:41aa")}), Q_ARG(QString, QStringLiteral("2 tabs"))));
        QVERIFY(described);
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("2 tabs"));
        const QVariantMap slice1 = pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList().value(1).toMap();
        QCOMPARE(slice1.value(QStringLiteral("description")).toString(), QStringLiteral("2 tabs"));
        QCOMPARE(slice1.value(QStringLiteral("accessibleDescription")).toString(), QStringLiteral("2 tabs")); // said as drawn
        QCOMPARE(pie->property("hubAccessibleDescription").toString(), QStringLiteral("2 tabs"));
        // A spoken text of its own: drawn "…", said nothing.
        QVERIFY(QMetaObject::invokeMethod(pie, "setDescription", Q_RETURN_ARG(bool, described),
                                          Q_ARG(QStringList, QStringList{QStringLiteral("window:41aa")}), Q_ARG(QString, QStringLiteral("…")),
                                          Q_ARG(QVariant, QString())));
        QVERIFY(described);
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("…"));
        QCOMPARE(pie->property("hubAccessibleDescription").toString(), QString());
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList().value(1).toMap()
                     .value(QStringLiteral("accessibleDescription")).toString(), QString());
        QMetaObject::invokeMethod(pie, "setDescription", Q_RETURN_ARG(bool, described),
                                  Q_ARG(QStringList, QStringList{QStringLiteral("window:41aa")}), Q_ARG(QString, QStringLiteral("2 tabs")));
        QCOMPARE(pie->property("hubAccessibleDescription").toString(), QStringLiteral("2 tabs"));

        // Live dimming (setEnabled, for the Table): the slice map shows it at once.
        bool dimmed = false;
        QVERIFY(QMetaObject::invokeMethod(pie, "setEnabled", Q_RETURN_ARG(bool, dimmed),
                                          Q_ARG(QStringList, QStringList{QStringLiteral("window:41aa")}), Q_ARG(bool, false)));
        QVERIFY(dimmed);
        QVERIFY(!pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList().value(1).toMap().value(QStringLiteral("enabled")).toBool());
        QMetaObject::invokeMethod(pie, "setEnabled", Q_RETURN_ARG(bool, dimmed), Q_ARG(QStringList, QStringList{QStringLiteral("window:41aa")}), Q_ARG(bool, true));
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640 + 300), Q_ARG(qreal, 400 + 170));

        QSignalSpy activated(pie, SIGNAL(activated(QStringList, QString, QVariantMap)));
        QMetaObject::invokeMethod(pie, "pointerPressed", Q_ARG(qreal, 640 + 300), Q_ARG(qreal, 400 + 170));
        QMetaObject::invokeMethod(pie, "pointerReleased", Q_ARG(qreal, 640 + 300), Q_ARG(qreal, 400 + 170));
        QCOMPARE(activated.size(), 1);
        QCOMPARE(activated.at(0).at(1).toString(), QStringLiteral("window.activate"));
        QCOMPARE(activated.at(0).at(2).toMap().value(QStringLiteral("window")).toString(), QStringLiteral("41aa"));
        QVERIFY(!pie->property("open").toBool());
    }

    // The aimed slice's shortcut shows in the hub, under its name (rule 2.34),
    // after its line if it has one; at rest, and on a slice with none, nothing.
    void theHubTeachesShortcuts()
    {
        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            PieController {
                screen: Qt.rect(0, 0, 1280, 800)
                function open() {
                    return summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "edit", label: "Edit", items: [
                        { id: "copy", label: "Copy", shortcut: "Ctrl+C", action: { type: "t" } },
                        { id: "rename", label: "Rename", description: "In place", shortcut: "F2", action: { type: "t" } },
                        { id: "cut", label: "Cut", action: { type: "t" } } ] } }), 640, 400, PieController.NodeChain, false, false)
                }
            }
        )", QUrl(QStringLiteral("file:///shortcuts_test.qml")));
        QScopedPointer<QObject> pie(component.create());
        QVERIFY2(pie, qPrintable(component.errorString()));
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(pie.data(), "open", Q_RETURN_ARG(QVariant, ok)));
        QVERIFY(ok.toBool());
        QCOMPARE(pie->property("hubDescription").toString(), QString());
        const QString copy = QKeySequence(Qt::CTRL | Qt::Key_C).toString(QKeySequence::NativeText);
        QMetaObject::invokeMethod(pie.data(), "step", Q_ARG(int, 1));
        QCOMPARE(pie->property("hubDescription").toString(), copy);
        QCOMPARE(pie->property("hubAccessibleDescription").toString(), copy);
        QMetaObject::invokeMethod(pie.data(), "step", Q_ARG(int, 1));
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("In place · F2"));
        QMetaObject::invokeMethod(pie.data(), "step", Q_ARG(int, 1));
        QCOMPARE(pie->property("hubDescription").toString(), QString());
    }


    // The Back slice of a child pie is off for now (removed by the
    // maintainer, 2026-12-01): a child pie's slices are its items alone.
    void noBackSliceByDefault()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 500, 400, PieController.NodeChain, false, false, "test") }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        const QString json = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 1, "menu": {"id": "r", "label": "Root", "items": [
            {"id": "a", "label": "Open", "items": [{"id": "a1", "label": "One", "action": {"type": "t"}},
                                                    {"id": "a2", "label": "Two", "action": {"type": "t"}},
                                                    {"id": "a3", "label": "Three", "action": {"type": "t"}}]},
            {"id": "b", "label": "Bee", "action": {"type": "t"}},
            {"id": "c", "label": "Sea", "action": {"type": "t"}}]}})");
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json)));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList().size(), 3); // the root: no Back
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        QMetaObject::invokeMethod(pie, "select");
        const QVariantList slices = pie->property("levels").toList().value(1).toMap().value(QStringLiteral("slices")).toList();
        QCOMPARE(slices.size(), 3);
        for (const QVariant &v : slices) {
            QVERIFY(!v.toMap().value(QStringLiteral("back")).toBool());
        }
        QVERIFY(!pie->property("backAimed").toBool());
    }

    // The List form (rule 2.41): summonJson's `form` argument.
    void listFormFromQml()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json, form) { return pie.summonJson(json, 640, 400, PieController.NodeChain, false, true, "", form) }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800) }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString json = QString::fromUtf8(f.readAll());
        QVariant ok;

        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, QStringLiteral("menu"))));
        QVERIFY(!ok.toBool());
        QVERIFY(pie->property("lastError").toString().contains(QStringLiteral("\"list\"")));
        QVERIFY(!pie->property("open").toBool());

        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, QStringLiteral("list"))));
        QVERIFY(ok.toBool());
        QVERIFY(pie->property("listForm").toBool());
        const QVariantMap level = pie->property("levels").toList().value(0).toMap();
        QCOMPARE(level.value(QStringLiteral("form")).toInt(), 3); // PieController.List
        QVERIFY(level.value(QStringLiteral("x")).toReal() > 640);
        QVERIFY(level.value(QStringLiteral("y")).toReal() > 400);

        if (const QByteArray out = qgetenv("TICKTOCK_RENDERER_SNAPSHOT_LIST"); !out.isEmpty()) {
            auto *window = qobject_cast<QQuickWindow *>(root.data());
            QVERIFY(QTest::qWaitForWindowExposed(window));
            QTest::qWait(100);
            QVERIFY(window->grabWindow().save(QString::fromLocal8Bit(out)));
        }

        // The summon's press released where it began: still open.
        QMetaObject::invokeMethod(pie, "pointerReleased", Q_ARG(qreal, 640), Q_ARG(qreal, 400));
        QVERIFY(pie->property("open").toBool());

        // "auto" (or nothing) is the usual pie again.
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, QStringLiteral("auto"))));
        QVERIFY(ok.toBool());
        QVERIFY(!pie->property("listForm").toBool());
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("form")).toInt(), 0);
    }

    // The maintainer, 2026-12-25: a pie moved to fit on screen aims nothing
    // until the pointer moves. Through the controller: summoned 100 px from
    // the bottom-left corner it opens as a quarter fan in the corner, and the
    // resting pointer's report aims nothing; the first motion aims. With
    // `input` "touch" the same report aims at once, as before.
    void shiftedPieWaitsForMotion()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController pie: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                function summon(json) { return pie.summonJson(json, 100, 700, PieController.NodeChain, false, false) }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("pie").value<QObject *>();
        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString json = QString::fromUtf8(f.readAll());
        const auto summon = [&] {
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json));
            return ok.toBool();
        };
        const auto moveTo = [&](qreal x, qreal y) {
            QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, x), Q_ARG(qreal, y));
        };

        QCOMPARE(pie->property("input").toString(), QStringLiteral("mouse"));
        QVERIFY(summon());
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("form")).toInt(), 2); // PieController.CornerFan
        moveTo(100, 700);
        QCOMPARE(pie->property("aimedIndex").toInt(), -1);
        moveTo(104, 700);
        QVERIFY(pie->property("aimedIndex").toInt() >= 0);

        pie->setProperty("input", QStringLiteral("touch"));
        QVERIFY(summon());
        moveTo(100, 700);
        QVERIFY(pie->property("aimedIndex").toInt() >= 0);
    }

    // Rule 2.41 everywhere (the maintainer, 2026-12-10): any Shift+right-click
    // opens that pie's classic list, with no help from the host. The host
    // here summons from a MouseArea's press (or release) handler, as hosts
    // do; the engine reads the button and Shift from that event. A plain
    // right-click opens the pie; an explicit form wins; the fan and ring
    // calls take the same `form`.
    void shiftRightClickOpensTheList()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                property string json
                property string askForm: ""
                property string shape: "pie"
                property bool onRelease: false
                property bool ok: false
                function summon() {
                    if (shape === "fan")
                        ok = pie.summonFanJson(json, 640, 800, PieController.EdgeFan, 270, true, -1, PieController.NodeChain, false, true, "", -1, true, Qt.rect(0, 0, 0, 0), askForm)
                    else if (shape === "ring")
                        ok = pie.summonRingJson(json, 600, 380, 80, 40, false, PieController.NodeChain, false, true, "", askForm)
                    else
                        ok = pie.summonJson(json, 640, 400, PieController.NodeChain, false, true, "", askForm)
                }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: if (!onRelease) summon()
                    onReleased: if (onRelease) summon()
                }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QObject *pie = root->property("controller").value<QObject *>();
        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        root->setProperty("json", QString::fromUtf8(f.readAll()));

        struct Case {
            const char *name;
            const char *shape;
            const char *form;
            Qt::MouseButton button;
            Qt::KeyboardModifiers modifiers;
            bool onRelease;
            bool list;
        };
        const Case cases[] = {
            {"Shift+right press", "pie", "", Qt::RightButton, Qt::ShiftModifier, false, true},
            {"plain right press", "pie", "", Qt::RightButton, Qt::NoModifier, false, false},
            {"Shift+left press", "pie", "", Qt::LeftButton, Qt::ShiftModifier, false, false},
            {"Shift+right release", "pie", "auto", Qt::RightButton, Qt::ShiftModifier, true, true},
            {"Shift+right, explicit pie", "pie", "pie", Qt::RightButton, Qt::ShiftModifier, false, false},
            {"plain right, explicit list", "pie", "list", Qt::RightButton, Qt::NoModifier, false, true},
            {"fan, Shift+right", "fan", "", Qt::RightButton, Qt::ShiftModifier, false, true},
            {"fan, plain right", "fan", "", Qt::RightButton, Qt::NoModifier, false, false},
            {"fan, explicit list", "fan", "list", Qt::LeftButton, Qt::NoModifier, false, true},
            {"ring, Shift+right", "ring", "", Qt::RightButton, Qt::ShiftModifier, false, true},
            {"ring, Shift+right, explicit pie", "ring", "pie", Qt::RightButton, Qt::ShiftModifier, false, false},
        };
        for (const Case &k : cases) {
            const QString where = QString::fromLatin1(k.name);
            QMetaObject::invokeMethod(pie, "dismiss");
            root->setProperty("shape", QString::fromLatin1(k.shape));
            root->setProperty("askForm", QString::fromLatin1(k.form));
            root->setProperty("onRelease", k.onRelease);
            root->setProperty("ok", false);
            QTest::mouseClick(window, k.button, k.modifiers, QPoint(640, 400));
            QVERIFY2(root->property("ok").toBool(), qPrintable(where + QStringLiteral(": ") + pie->property("lastError").toString()));
            QVERIFY2(pie->property("open").toBool(), qPrintable(where));
            QVERIFY2(pie->property("listForm").toBool() == k.list, qPrintable(where));
            const QVariantMap level = pie->property("levels").toList().value(0).toMap();
            const int form = level.value(QStringLiteral("form")).toInt();
            QVERIFY2((form == 3) == k.list, qPrintable(where + QStringLiteral(": form %1").arg(form))); // PieController.List
            if (k.list && qstrcmp(k.shape, "ring") == 0) {
                // Beside the content it would have ringed, not over it.
                QVERIFY2(level.value(QStringLiteral("x")).toReal() >= 680 - 1e-6, qPrintable(where));
            }
        }

        // The press is the trigger only for a moment: a summon long after it,
        // with no pointer event of its own (a timer, D-Bus), opens the pie.
        QMetaObject::invokeMethod(pie, "dismiss");
        root->setProperty("shape", QStringLiteral("pie"));
        root->setProperty("askForm", QString());
        root->setProperty("onRelease", false);
        QTest::mouseClick(window, Qt::RightButton, Qt::ShiftModifier, QPoint(640, 400));
        QVERIFY(pie->property("listForm").toBool());
        QMetaObject::invokeMethod(pie, "dismiss");
        QTest::qWait(450);
        QMetaObject::invokeMethod(root.data(), "summon");
        QVERIFY(pie->property("open").toBool());
        QVERIFY(!pie->property("listForm").toBool());

        // An unknown form is refused, on every summon call.
        for (const char *shape : {"pie", "fan", "ring"}) {
            QMetaObject::invokeMethod(pie, "dismiss");
            root->setProperty("shape", QString::fromLatin1(shape));
            root->setProperty("askForm", QStringLiteral("menu"));
            QMetaObject::invokeMethod(root.data(), "summon");
            QVERIFY(!root->property("ok").toBool());
            QVERIFY(pie->property("lastError").toString().contains(QStringLiteral("\"pie\"")));
            QVERIFY(!pie->property("open").toBool());
        }
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // Live walk shift-list-2 (07c, 2026-12-10): a classic list draws its
    // plate and nothing else. Nothing of a pie (rim, ticks, hub, a pie still
    // fading from the summon before) lies outside it, and the window behind
    // never shows through it: not between rows, not under a disabled row or
    // a gap. Drawn over black and over white, every pixel outside the plate
    // is the background, and every pixel inside it is the same in both.
    void listFormDrawsOnlyItsPlate()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 800; height: 600; visible: true
                color: "black"
                property alias controller: pie
                property alias view: pieView
                function summon(json, form) { return pie.summonJson(json, 300, 200, PieController.NodeChain, false, true, "", form) }
                PieController { id: pie; screen: Qt.rect(0, 0, 800, 600); rememberZoom: false }
                PieView { id: pieView; anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QObject *pie = root->property("controller").value<QObject *>();
        QObject *view = root->property("view").value<QObject *>();
        // A title bar's menu, with a disabled row and a gap among the rows.
        const QString json = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "w", "label": "Window", "items": [
            {"id": "max", "label": "Maximize", "items": [{"id": "v", "label": "Vertically", "action": {"type": "t"}}]},
            {"id": "top", "label": "Keep on top", "action": {"type": "t"}},
            {"id": "shade", "label": "Shade", "enabled": false, "action": {"type": "t"}},
            {"gap": true},
            {"id": "close", "label": "Close", "separator": true, "action": {"type": "t"}},
            {"id": "min", "label": "Minimize", "action": {"type": "t"}}]}})");
        const auto summon = [&](const char *form) {
            QVariant ok;
            QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, QString::fromLatin1(form))));
            QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        };
        const auto check = [&](const QString &where) {
            const QVariantList levels = pie->property("levels").toList();
            QCOMPARE(levels.size(), 1);
            const QVariantMap level = levels.value(0).toMap();
            QCOMPARE(level.value(QStringLiteral("form")).toInt(), 3); // PieController.List
            const qreal rows = level.value(QStringLiteral("slices")).toList().size();
            const QRectF plate(level.value(QStringLiteral("x")).toReal(), level.value(QStringLiteral("y")).toReal(),
                               level.value(QStringLiteral("width")).toReal(), level.value(QStringLiteral("height")).toReal());
            // The header (rule 2.42) and the rows: the whole plate.
            QVERIFY2(level.value(QStringLiteral("headerHeight")).toReal() > 0, qPrintable(where));
            QVERIFY2(plate.height() >= level.value(QStringLiteral("rowHeight")).toReal() * rows, qPrintable(where));
            QVERIFY2(plate.width() > 0 && plate.height() > 0, qPrintable(where));
            // Pixels the plate's edge only partly covers may blend.
            const QRect inside(QPoint(qCeil(plate.left()), qCeil(plate.top())), QPoint(qFloor(plate.right()) - 1, qFloor(plate.bottom()) - 1));
            const QRect touched(QPoint(qFloor(plate.left()), qFloor(plate.top())), QPoint(qCeil(plate.right()) - 1, qCeil(plate.bottom()) - 1));
            root->setProperty("color", QColor(Qt::black));
            const QImage onBlack = window->grabWindow();
            root->setProperty("color", QColor(Qt::white));
            const QImage onWhite = window->grabWindow();
            root->setProperty("color", QColor(Qt::black));
            QCOMPARE(onBlack.size(), onWhite.size());
            if (const QByteArray out = qgetenv("TICKTOCK_RENDERER_SNAPSHOT_LIST_PLATE"); !out.isEmpty()) {
                onWhite.save(QString::fromLocal8Bit(out));
            }
            // Over black and over white an opaque pixel differs by blending's
            // rounding at most; the window showing through at any alpha a
            // person could see (a seam, a dimmed row) differs by far more.
            const auto apart = [](QRgb b, QRgb w) {
                return std::max({std::abs(qRed(b) - qRed(w)), std::abs(qGreen(b) - qGreen(w)), std::abs(qBlue(b) - qBlue(w))});
            };
            int worst = 0;
            int rounded = 0;
            for (int y = 0; y < onBlack.height(); ++y) {
                for (int x = 0; x < onBlack.width(); ++x) {
                    const QPoint p(x, y);
                    const QRgb b = onBlack.pixel(p);
                    const QRgb w = onWhite.pixel(p);
                    const QString at = where + QStringLiteral(": pixel (%1, %2), plate (%3, %4) %5 x %6, %7 over black, %8 over white")
                                                   .arg(x).arg(y).arg(plate.x()).arg(plate.y()).arg(plate.width()).arg(plate.height())
                                                   .arg(b & RGB_MASK, 6, 16, QLatin1Char('0')).arg(w & RGB_MASK, 6, 16, QLatin1Char('0'));
                    if (!touched.contains(p)) {
                        QVERIFY2((b & RGB_MASK) == 0x000000 && (w & RGB_MASK) == 0xffffff, qPrintable(at + QStringLiteral(": drawn outside the plate")));
                    } else if (inside.contains(p)) {
                        const int d = apart(b, w);
                        worst = std::max(worst, d);
                        rounded += d > 0 ? 1 : 0;
                        QVERIFY2(d <= 2, qPrintable(at + QStringLiteral(": the window shows through the plate")));
                    }
                }
            }
            qDebug("%s: %d pixels of the plate differ by rounding, at most %d", qPrintable(where), rounded, worst);
        };

        // Opened as a list.
        summon("list");
        QTest::qWait(50);
        check(QStringLiteral("list"));

        // A pie that is open turns into the list.
        QMetaObject::invokeMethod(pie, "dismiss");
        summon("pie");
        QVERIFY(!pie->property("listForm").toBool());
        summon("list");
        QTest::qWait(50);
        check(QStringLiteral("list over an open pie"));

        // With motion: a pie closed just before leaves nothing behind once
        // the list has bloomed.
        QMetaObject::invokeMethod(pie, "dismiss");
        view->setProperty("motionScale", 1.0);
        QTest::qWait(400);
        summon("pie");
        QTest::qWait(350);
        QMetaObject::invokeMethod(pie, "dismiss");
        summon("list");
        QTest::qWait(800);
        check(QStringLiteral("list after a pie closed"));
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // The rotating pull (decision 17 refined, the maintainer, 2026-12-10):
    // tick-tock-controls hands the pointer's direction to setPullAngle; the
    // ring turns, the hub does not (its pixels are the same at 90 degrees as
    // at 0), and endPull eases it back, or snaps it with no motion.
    void rotatingPullTurnsTheRingNotTheHub()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true; color: "white"
                property alias controller: pie
                function summon() {
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "files", label: "Files", items: [
                        { id: "open", label: "Open", action: { type: "t" } },
                        { id: "copy", label: "Copy", action: { type: "t" } },
                        { id: "delete", label: "Delete", action: { type: "t" }, control: { type: "pull" } },
                        { id: "rename", label: "Rename", action: { type: "t" } }] } }), 640, 400, PieController.NodeChain, false, false)
                }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; controlsAvailable: true; pullMotionScale: 0 }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QObject *pie = root->property("controller").value<QObject *>();
        // The turn carried in `levels` (a look that does not turn the ring
        // itself); rotatingPullAsATransform() checks the transform mode.
        pie->setProperty("ringTurnTransform", false);
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok)));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        const auto level = [&] {
            return pie->property("levels").toList().value(0).toMap();
        };
        const auto slice = [&](int i) {
            return level().value(QStringLiteral("slices")).toList().value(i).toMap();
        };
        const QVariantMap still = level();
        QCOMPARE(still.value(QStringLiteral("rotation")).toReal(), 0.0);
        QCOMPARE(slice(2).value(QStringLiteral("center")).toReal(), 180.0); // Delete points down
        const qreal hubR = still.value(QStringLiteral("hubRadius")).toReal();
        QTest::qWait(50);
        const QImage before = window->grabWindow();

        bool turned = false;
        QVERIFY(QMetaObject::invokeMethod(pie, "setPullAngle", Q_RETURN_ARG(bool, turned), Q_ARG(int, 2), Q_ARG(qreal, 60)));
        QVERIFY(turned);
        const QVariantMap rotated = level();
        QCOMPARE(rotated.value(QStringLiteral("rotation")).toReal(), -120.0); // 60 is not a multiple of a slice: the boundaries move
        QCOMPARE(slice(2).value(QStringLiteral("center")).toReal(), 60.0); // now toward the pointer
        QCOMPARE(slice(0).value(QStringLiteral("center")).toReal(), 240.0); // the ring turned as one
        // The hub's keys do not turn.
        for (const char *key : {"x", "y", "hubRadius", "hubTextX", "hubTextY", "hubTextWidth", "hubTextHeight"}) {
            QCOMPARE(rotated.value(QString::fromLatin1(key)).toReal(), still.value(QString::fromLatin1(key)).toReal());
        }
        // The icons turned with their slices: Delete's is up and right of the hub now.
        QVERIFY(slice(2).value(QStringLiteral("iconX")).toReal() > 640 + hubR);
        QTest::qWait(50);
        const QImage after = window->grabWindow();
        if (const QByteArray out = qgetenv("TICKTOCK_RENDERER_SNAPSHOT_PULL"); !out.isEmpty()) {
            QVERIFY(after.save(QString::fromLocal8Bit(out)));
        }
        // The hub's pixels are the same; the ring's are not.
        const qreal dpr = before.devicePixelRatio();
        int hubDiff = 0, ringDiff = 0;
        for (int y = -int(hubR); y <= int(hubR); ++y) {
            for (int x = -int(hubR); x <= int(hubR); ++x) {
                const qreal d = std::hypot(x, y);
                const QPoint p(int((640 + x) * dpr), int((400 + y) * dpr));
                if (d < hubR * 0.85 && before.pixel(p) != after.pixel(p)) {
                    ++hubDiff;
                }
            }
        }
        for (int a = 0; a < 360; a += 5) {
            const qreal r = (hubR + still.value(QStringLiteral("radius")).toReal()) / 2;
            const QPoint p(int((640 + r * std::sin(qDegreesToRadians(a + 1.0))) * dpr), int((400 - r * std::cos(qDegreesToRadians(a + 1.0))) * dpr));
            if (before.pixel(p) != after.pixel(p)) {
                ++ringDiff;
            }
        }
        QCOMPARE(hubDiff, 0);
        QVERIFY(ringDiff > 0);

        // Not for a plain slice.
        QVERIFY(QMetaObject::invokeMethod(pie, "setPullAngle", Q_RETURN_ARG(bool, turned), Q_ARG(int, 0), Q_ARG(qreal, 90)));
        QVERIFY(!turned);

        // No motion: endPull snaps back.
        QMetaObject::invokeMethod(pie, "endPull");
        QCOMPARE(level().value(QStringLiteral("rotation")).toReal(), 0.0);
        QCOMPARE(slice(2).value(QStringLiteral("center")).toReal(), 180.0);

        // With motion: drawn turned back over the ease, then exactly home.
        pie->setProperty("pullMotionScale", 1.0);
        QVERIFY(QMetaObject::invokeMethod(pie, "setPullAngle", Q_RETURN_ARG(bool, turned), Q_ARG(int, 2), Q_ARG(qreal, 90)));
        QVERIFY(turned);
        QMetaObject::invokeMethod(pie, "endPull");
        QTest::qWait(120);
        const qreal midway = level().value(QStringLiteral("rotation")).toReal();
        QVERIFY2(midway < 0 && midway > -90, qPrintable(QString::number(midway)));
        QTRY_COMPARE(level().value(QStringLiteral("rotation")).toReal(), 0.0);
        QCOMPARE(slice(2).value(QStringLiteral("center")).toReal(), 180.0);
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // Performance pass (2026-12-13): a look that turns the ring itself
    // (PlaceholderLook) gets the rotating pull as PieController.ringTurn.
    // Moves of a pull under way, and the ease back, change only that: `levels`
    // is not re-emitted, so a frame costs one transform. What is drawn is the
    // same as with the turn carried in `levels`.
    void rotatingPullAsATransform()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true; color: "white"
                property alias controller: pie
                function summon() {
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "files", label: "Files", items: [
                        { id: "open", label: "Open", action: { type: "t" } },
                        { id: "copy", label: "Copy", action: { type: "t" } },
                        { id: "delete", label: "Delete", action: { type: "t" }, control: { type: "pull" } },
                        { id: "rename", label: "Rename", action: { type: "t" } }] } }), 640, 400, PieController.NodeChain, false, false)
                }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; controlsAvailable: true; pullMotionScale: 0 }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QObject *pie = root->property("controller").value<QObject *>();
        QVERIFY(pie->property("ringTurnTransform").toBool()); // PlaceholderLook declares it
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok)));
        QVERIFY(ok.toBool());
        const auto level = [&] {
            return pie->property("levels").toList().value(0).toMap();
        };
        const auto slice = [&](int i) {
            return level().value(QStringLiteral("slices")).toList().value(i).toMap();
        };
        const auto turn = [&](qreal angle) {
            bool turned = false;
            QMetaObject::invokeMethod(pie, "setPullAngle", Q_RETURN_ARG(bool, turned), Q_ARG(int, 2), Q_ARG(qreal, angle));
            return turned;
        };
        QVERIFY(turn(90)); // the pull engages: one ordinary change
        QSignalSpy changed(pie, SIGNAL(changed()));
        QSignalSpy turnChanged(pie, SIGNAL(ringTurnChanged()));
        QVERIFY(turn(75));
        QVERIFY(turn(60));
        QCOMPARE(changed.count(), 0); // `levels` is not rebuilt for a move
        QCOMPARE(turnChanged.count(), 2);
        QCOMPARE(pie->property("ringTurn").toReal(), -120.0);
        QCOMPARE(pie->property("ringTurnLevel").toInt(), 0);
        QCOMPARE(level().value(QStringLiteral("rotation")).toReal(), 0.0);
        QCOMPARE(slice(2).value(QStringLiteral("center")).toReal(), 180.0); // its own angle
        QTest::qWait(50);
        const QImage asTransform = window->grabWindow();

        // The same turn carried in `levels`: the same pixels.
        pie->setProperty("ringTurnTransform", false);
        QVERIFY(turn(60));
        QCOMPARE(slice(2).value(QStringLiteral("center")).toReal(), 60.0);
        QTest::qWait(50);
        const QImage inLevels = window->grabWindow();
        QCOMPARE(asTransform.size(), inLevels.size());
        int differ = 0, pie_ = 0;
        const qreal dpr = asTransform.devicePixelRatio();
        const qreal rim = level().value(QStringLiteral("radius")).toReal() * dpr;
        for (int y = int(400 * dpr - rim); y < int(400 * dpr + rim); ++y) {
            for (int x = int(640 * dpr - rim); x < int(640 * dpr + rim); ++x) {
                ++pie_;
                const QColor a = asTransform.pixelColor(x, y), b = inLevels.pixelColor(x, y);
                if (std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()) > 90) {
                    ++differ;
                }
            }
        }
        // Edges and glyphs drawn through a rotation are anti-aliased a little
        // differently (483 of 90000 on the Dell); a misplaced slice or label
        // would be thousands.
        qDebug("turn as a transform: %d of %d pixels differ from the turn in levels", differ, pie_);
        QVERIFY2(differ < pie_ / 100, qPrintable(QStringLiteral("%1 of %2 pixels differ").arg(differ).arg(pie_)));

        // The ease back changes only the turn too.
        pie->setProperty("ringTurnTransform", true);
        pie->setProperty("pullMotionScale", 1.0);
        QVERIFY(turn(90));
        QVERIFY(turn(80));
        changed.clear();
        turnChanged.clear();
        QMetaObject::invokeMethod(pie, "endPull");
        QTRY_COMPARE(pie->property("ringTurnLevel").toInt(), -1);
        QCOMPARE(pie->property("ringTurn").toReal(), 0.0);
        QVERIFY2(turnChanged.count() > 3, qPrintable(QString::number(turnChanged.count())));
        QVERIFY2(changed.count() <= 1, qPrintable(QString::number(changed.count()))); // endPull itself
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // Decisions 7, 8 and 11 (2026-12-01): a change of form while open (here a
    // zoom step that turns a pie into an edge fan) is animated: each slice
    // swings to its new place instead of jumping. Selection never waits.
    void changeOfFormIsAnimated()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                property alias view: pieView
                function summon(json) { return pie.summonJson(json, 640, 620, PieController.NodeChain, false, false) }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { id: pieView; anchors.fill: parent; controller: pie; motionScale: 1 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QString::fromUtf8(f.readAll()))));
        QVERIFY(ok.toBool());
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("form")).toInt(), 0); // Full: 180 px from the bottom, past rim and overhang (171)
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        // The look's items are visual children, not QObject children.
        std::function<QQuickItem *(QQuickItem *)> findSlice0 = [&](QQuickItem *item) -> QQuickItem * {
            if (item->objectName() == QLatin1String("slice0")) {
                return item;
            }
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = findSlice0(child)) {
                    return found;
                }
            }
            return nullptr;
        };
        QQuickItem *slice = nullptr;
        QTRY_VERIFY((slice = findSlice0(window->contentItem())));
        const qreal before = slice->property("shownCenter").toReal();

        QMetaObject::invokeMethod(pie, "zoomBy", Q_ARG(int, 1)); // rim and overhang 191.5 px: past the bottom edge
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("form")).toInt(), 1); // EdgeFan
        const qreal target = slice->property("targetCenter").toReal();
        QVERIFY(std::fabs(std::remainder(target - before, 360.0)) > 1); // it has somewhere to go
        // Not there at once (the delegate survived the change and animates)...
        QVERIFY(std::fabs(std::remainder(slice->property("shownCenter").toReal() - target, 360.0)) > 1);
        // ...and there in the end, the short way round.
        QTRY_VERIFY(std::fabs(std::remainder(slice->property("shownCenter").toReal() - target, 360.0)) < 1e-3);
    }

    // Round a fan at an edge or in a corner the hub's text of a child ring
    // stays in the part of the hub that is on the screen, as the fan's own.
    void aRingsHubTextStaysInTheFansHub()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import org.ticktock.pieengine
            PieController {
                screen: Qt.rect(0, 0, 1280, 800)
                function open(at) {
                    return summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 1, menu: { id: "m", label: "M", items: [
                        { id: "a", label: "A", items: [{ id: "b", label: "B", action: { type: "t" } }, { id: "c", label: "C", action: { type: "t" } }] },
                        { id: "d", label: "D", action: { type: "t" } }, { id: "e", label: "E", action: { type: "t" } }] } }),
                        at.x, at.y, PieController.ChildRing, false, false)
                }
            }
        )", QUrl(QStringLiteral("file:///renderer_ring_test.qml")));
        QScopedPointer<QObject> pie(component.create());
        QVERIFY2(pie, qPrintable(component.errorString()));
        for (const QString &input : {QStringLiteral("touch"), QStringLiteral("keyboard")}) {
            pie->setProperty("input", input);
            for (const QPointF &at : {QPointF(640, 798), QPointF(640, 2), QPointF(2, 400), QPointF(1278, 400), QPointF(2, 2), QPointF(1278, 798), QPointF(640, 400)}) {
                QVariant ok;
                QVERIFY(QMetaObject::invokeMethod(pie.data(), "open", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, at)));
                QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
                QVERIFY(QMetaObject::invokeMethod(pie.data(), "step", Q_ARG(int, 1)));
                QVERIFY(QMetaObject::invokeMethod(pie.data(), "select"));
                const QVariantList levels = pie->property("levels").toList();
                QCOMPARE(levels.size(), 2);
                const QVariantMap fan = levels.at(0).toMap(), ring = levels.at(1).toMap();
                QCOMPARE(ring.value(QStringLiteral("form")).toInt(), 6); // Arc
                const bool moved = input == QLatin1String("touch"); // the keyboard's: in the middle, as it was
                for (const char *key : {"hubTextX", "hubTextY", "hubTextWidth", "hubTextHeight"}) {
                    if (moved) {
                        QCOMPARE(ring.value(QLatin1String(key)), fan.value(QLatin1String(key)));
                    }
                }
                if (!moved) {
                    QCOMPARE(ring.value(QStringLiteral("hubTextX")), ring.value(QStringLiteral("x")));
                    QCOMPARE(ring.value(QStringLiteral("hubTextY")), ring.value(QStringLiteral("y")));
                }
                QMetaObject::invokeMethod(pie.data(), "dismiss");
            }
        }
    }

    // A hubless fan from The Timepiece (rule 4.2): no hub is drawn, and the
    // aimed name sits on the plate past the apex, on the fan's center line.
    void hublessFanShowsThePlate()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonFanJson(json, 640, 770, PieController.EdgeFan, 270, true, 30, PieController.NodeChain, true, true) }
                function summonFull(json) { return pie.summonFanJson(json, 0, 0, PieController.Full, 0, true, -1, PieController.NodeChain, false, false) }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800) }
                PieView { id: view; objectName: "view"; anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_fan_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QString::fromUtf8(f.readAll()))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        const QVariantMap level = pie->property("levels").toList().value(0).toMap();
        QVERIFY(level.value(QStringLiteral("hubless")).toBool());
        QCOMPARE(level.value(QStringLiteral("x")).toDouble(), 640.0);
        QCOMPARE(level.value(QStringLiteral("y")).toDouble(), 770.0);
        QCOMPARE(level.value(QStringLiteral("form")).toInt(), 1); // EdgeFan
        // Its hub text sits above the apex, in the hub's visible half (so
        // The Timepiece at the fan's base doesn't cover it): on the fan's
        // centre line, out from the apex but inside the hub, in a box that
        // fits that half (XC-1, themes' check).
        const qreal mid = (level.value(QStringLiteral("spanStart")).toReal() + level.value(QStringLiteral("span")).toReal() / 2) * M_PI / 180;
        const qreal tx = level.value(QStringLiteral("hubTextX")).toReal() - level.value(QStringLiteral("x")).toReal();
        const qreal ty = level.value(QStringLiteral("hubTextY")).toReal() - level.value(QStringLiteral("y")).toReal();
        const qreal along = tx * std::sin(mid) - ty * std::cos(mid);
        QVERIFY(std::abs(tx * std::cos(mid) + ty * std::sin(mid)) < 1e-6); // on the centre line
        QVERIFY(along > 0 && along < level.value(QStringLiteral("hubRadius")).toReal());
        QVERIFY(level.value(QStringLiteral("hubTextWidth")).toReal() < 2 * level.value(QStringLiteral("hubRadius")).toReal());
        // The fan's radius is what metrics says, times the zoom: what The
        // Timepiece checks before it summons (fit or flip).
        const QVariantMap metrics = pie->property("metrics").toMap();
        QCOMPARE(metrics.value(QStringLiteral("radius")).toDouble(), 150.0);
        QCOMPARE(metrics.value(QStringLiteral("hubRadius")).toDouble(), 54.0); // 0.36 of the rim (decided 2026-12-01)
        // A parent node: the mode-node plate's 40 beside a 220 rim (themes#98).
        QCOMPARE(metrics.value(QStringLiteral("nodeRadius")).toDouble(), 150.0 * 40 / 220);
        QCOMPARE(metrics.value(QStringLiteral("maxZoom")).toDouble(), 3.0);
        QCOMPARE(metrics.size(), 16); // with minSliceArc (LW-11), the list header and separator rows (rule 2.42)
        QCOMPARE(metrics.value(QStringLiteral("listHeaderHeight")).toDouble(), 58.0);
        QCOMPARE(metrics.value(QStringLiteral("listSeparatorHeight")).toDouble(), 13.0);
        QCOMPARE(metrics.value(QStringLiteral("commitDistanceMm")).toDouble(), 16.0);
        QVERIFY(metrics.value(QStringLiteral("commitDistance")).toDouble() > 0); // pixels, for older hosts
        // The density is read from the screen unless the host sets it.
        QVERIFY(pie->property("pixelsPerMillimetre").toDouble() > 0);
        pie->setProperty("pixelsPerMillimetre", 8.0);
        QCOMPARE(pie->property("pixelsPerMillimetre").toDouble(), 8.0);
        pie->setProperty("pixelsPerMillimetre", 0.0); // back to the screen's
        QVERIFY(pie->property("pixelsPerMillimetre").toDouble() > 0);
        QVERIFY(pie->property("pixelsPerMillimetre").toDouble() != 8.0);
        QCOMPARE(level.value(QStringLiteral("radius")).toDouble(), metrics.value(QStringLiteral("radius")).toDouble() * pie->property("zoom").toDouble());

        // Aim straight up: the middle slice of three.
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640), Q_ARG(qreal, 500));
        QCOMPARE(pie->property("aimedIndex").toInt(), 1);
        auto *plate = root->findChild<QQuickItem *>(QStringLiteral("plate"));
        QVERIFY(plate);
        QVERIFY(plate->isVisible());
        const double r = level.value(QStringLiteral("radius")).toDouble();
        QCOMPARE(qRound(plate->x() + plate->width() / 2), 640);
        QVERIFY(plate->y() + plate->height() < 770 - r); // past the rim, above the apex

        if (const QByteArray out = qgetenv("TICKTOCK_RENDERER_SNAPSHOT_FAN"); !out.isEmpty()) {
            auto *window = qobject_cast<QQuickWindow *>(root.data());
            QVERIFY(QTest::qWaitForWindowExposed(window));
            QTest::qWait(100);
            QVERIFY(window->grabWindow().save(QString::fromLocal8Bit(out)));
        }

        // A form that is not a fan is refused.
        QVariant refused;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summonFull", Q_RETURN_ARG(QVariant, refused), Q_ARG(QVariant, QStringLiteral("{}"))));
        QVERIFY(!refused.toBool());
    }

    // Rule 2.32 and plate p. 123: a hollow ring around a small widget. The
    // level says hollow and hubless; the look draws no hub disc, the home dot,
    // and the plate straight below the ring.
    void hollowRingWithPlate()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonRingJson(json, 540, 300, 200, 200, true, PieController.NodeChain, false, false) }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800) }
                PieView { id: view; objectName: "view"; anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_ring_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QString::fromUtf8(f.readAll()))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        const QVariantMap level = pie->property("levels").toList().value(0).toMap();
        QVERIFY(level.value(QStringLiteral("hollow")).toBool());
        QVERIFY(level.value(QStringLiteral("hubless")).toBool());
        QCOMPARE(level.value(QStringLiteral("x")).toDouble(), 640.0);
        QCOMPARE(level.value(QStringLiteral("y")).toDouble(), 400.0);
        QVERIFY(level.value(QStringLiteral("homeDotRadius")).toDouble() > 0);
        auto *dot = root->findChild<QQuickItem *>(QStringLiteral("homeDot"));
        QVERIFY(dot);
        QVERIFY(dot->isVisible());
        auto *plate = root->findChild<QQuickItem *>(QStringLiteral("plate"));
        QVERIFY(plate);
        QVERIFY(plate->isVisible());
        const double r = level.value(QStringLiteral("radius")).toDouble();
        QCOMPARE(qRound(plate->x() + plate->width() / 2), 640);
        QVERIFY(plate->y() > 400 + r); // below the ring

        if (const QByteArray out = qgetenv("TICKTOCK_RENDERER_SNAPSHOT_RING"); !out.isEmpty()) {
            auto *window = qobject_cast<QQuickWindow *>(root.data());
            QVERIFY(QTest::qWaitForWindowExposed(window));
            QTest::qWait(100);
            QVERIFY(window->grabWindow().save(QString::fromLocal8Bit(out)));
        }
    }

    // Decision 10 (2026-12-01): a pie of switches counts what is on at the
    // hub, "N on", kept and translated (KI18n; English with no catalog).
    void hubCountsWhatIsOn()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController controller: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                function summon(json) { return controller.summonJson(json, 640, 400, PieController.NodeChain, false, false) }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        const QString json = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "q", "label": "Quick settings", "items": [
            {"id": "wifi", "label": "Wi-Fi", "control": {"type": "flip"}, "checked": true},
            {"id": "bt", "label": "Bluetooth", "control": {"type": "flip"}, "checked": true},
            {"id": "dnd", "label": "Do not disturb", "control": {"type": "flip"}}]}})");
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json)));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("2 on")); // plate ctl-toggles: the count is the hub's name
        // How to flip one, in the words of the input in use (decided 2026-12-04).
        QCOMPARE(pie->property("input").toString(), QStringLiteral("mouse"));
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("Click to flip"));
        const QList<std::pair<QString, QString>> hints = {{QStringLiteral("touchpad"), QStringLiteral("Click to flip")},
                                                          {QStringLiteral("touch"), QStringLiteral("Tap to flip")},
                                                          {QStringLiteral("pen"), QStringLiteral("Tap to flip")},
                                                          {QStringLiteral("keyboard"), QStringLiteral("Press Enter to flip")},
                                                          {QStringLiteral("controller"), QStringLiteral("Press A to flip")},
                                                          {QStringLiteral("wand"), QStringLiteral("Click to flip")}};
        for (const auto &[input, hint] : hints) {
            pie->setProperty("input", input);
            QCOMPARE(pie->property("hubDescription").toString(), hint);
            QCOMPARE(pie->property("hubAccessibleDescription").toString(), hint);
        }
        pie->setProperty("input", QStringLiteral("mouse"));
        bool set = false;
        QMetaObject::invokeMethod(pie, "setChecked", Q_RETURN_ARG(bool, set), Q_ARG(QStringList, QStringList{QStringLiteral("bt")}), Q_ARG(bool, false));
        QVERIFY(set);
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("1 on"));
    }

    // Decision 46 (Timepiece): a busy item is dimmed in the slice map and the
    // look turns a spinner for it.
    void busySliceShowsASpinner()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 640, 400, PieController.NodeChain, false, false) }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 1 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "wifi", "label": "Wi-Fi", "items": [
            {"id": "scan", "label": "Searching…", "busy": true}]}})"))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        const QVariantMap slice = pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList().value(0).toMap();
        QVERIFY(slice.value(QStringLiteral("busy")).toBool());
        QVERIFY(!slice.value(QStringLiteral("enabled")).toBool());
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        std::function<QQuickItem *(QQuickItem *)> spinner = [&](QQuickItem *item) -> QQuickItem * {
            if (item->objectName() == QLatin1String("spinner") && item->isVisible()) {
                return item;
            }
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = spinner(child)) {
                    return found;
                }
            }
            return nullptr;
        };
        QQuickItem *s = nullptr;
        QTRY_VERIFY((s = spinner(window->contentItem())));
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const qreal first = s->rotation();
        QTRY_VERIFY(s->rotation() != first); // it turns
    }

    // PieView follows the animation speed setting unless a host overrides it
    // (docs/animation-speed.md): the look gets one factor per pie effect.
    void pieViewFollowsTheSpeedSetting()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Item {
                width: 400; height: 400
                property alias view: pieView
                PieController { id: pie; screen: Qt.rect(0, 0, 400, 400) }
                PieView { id: pieView; anchors.fill: parent; controller: pie }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *view = root->property("view").value<QObject *>();
        QCOMPARE(view->property("motionScale").toReal(), -1.0); // follow the setting
        QCOMPARE(view->property("effectiveMotionScale").toReal(), 1.0); // nothing set: Standard
        QObject *look = view->property("lookItem").value<QObject *>();
        QVERIFY(look);
        QCOMPARE(look->property("bloomMs").toInt(), 280);
        QCOMPARE(look->property("morphMs").toInt(), 240);
        // A host's override wins for every effect.
        view->setProperty("motionScale", 0.5);
        QObject *speed = view->property("speed").value<QObject *>();
        QCOMPARE(speed->property("zoom").toReal(), 0.5);
        QCOMPARE(speed->property("opening").toReal(), 0.5);
        QCOMPARE(look->property("bloomMs").toInt(), 140);
        QCOMPARE(look->property("fillMs").toInt(), 60);
        QCOMPARE(look->property("flipMs").toInt(), 180); // flip switches: the controls factor
        QCOMPARE(speed->property("controls").toReal(), 0.5);
        view->setProperty("motionScale", 0.0);
        QCOMPARE(look->property("morphMs").toInt(), 0);
    }

    // A gap: in the slice map with `gap`, drawn as nothing and left out of the
    // accessibility tree.
    void gapDrawsNothing()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 800; height: 600; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 400, 300, PieController.NodeChain, false, false) }
                PieController { id: pie; screen: Qt.rect(0, 0, 800, 600); rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "h", "label": "Home", "items": [
            {"id": "a", "label": "Apps", "action": {"type": "t"}}, {"gap": true}, {"id": "f", "label": "Files", "action": {"type": "t"}}]}})"))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        const QVariantList slices = pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList();
        QCOMPARE(slices.size(), 3);
        QVERIFY(slices.at(1).toMap().value(QStringLiteral("gap")).toBool());
        QVERIFY(!slices.at(1).toMap().value(QStringLiteral("enabled")).toBool());
        QVERIFY(!slices.at(0).toMap().value(QStringLiteral("gap")).toBool());
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        std::function<QQuickItem *(QQuickItem *, const QString &)> named = [&](QQuickItem *item, const QString &name) -> QQuickItem * {
            if (item->objectName() == name) {
                return item;
            }
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = named(child, name)) {
                    return found;
                }
            }
            return nullptr;
        };
        QQuickItem *gap = nullptr;
        QTRY_VERIFY((gap = named(window->contentItem(), QStringLiteral("slice1"))));
        QVERIFY(!gap->isVisible());
        QVERIFY(QQmlProperty(gap, QStringLiteral("Accessible.ignored"), qmlContext(gap)).read().toBool());
        QVERIFY(named(window->contentItem(), QStringLiteral("slice0"))->isVisible());
    }

    // The way back from the home pie (decided 2026-12-04, plate hub-home).
    void homePieLeadsBack()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController controller: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                function summon(json) { controller.backTarget = "trip-photos.zip"; return controller.summonJson(json, 640, 400, PieController.NodeChain, true, false) }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QString::fromUtf8(f.readAll()))));
        QVERIFY(ok.toBool());
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("← trip-photos.zip"));
        QCOMPARE(pie->property("hubAccessibleDescription").toString(), QStringLiteral("Back to trip-photos.zip"));
        QSignalSpy back(pie, SIGNAL(backRequested(qreal, qreal)));
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 940), Q_ARG(qreal, 400)); // out of the hub once
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640), Q_ARG(qreal, 400));
        QVERIFY(pie->property("hubAimed").toBool());
        QCOMPARE(pie->property("hubIcon").toString(), QStringLiteral("go-previous"));
        QMetaObject::invokeMethod(pie, "pointerPressed", Q_ARG(qreal, 640), Q_ARG(qreal, 400));
        QMetaObject::invokeMethod(pie, "pointerReleased", Q_ARG(qreal, 640), Q_ARG(qreal, 400));
        QCOMPARE(back.size(), 1);
        QCOMPARE(back.at(0).at(0).toReal(), 640.0);
        QVERIFY(pie->property("open").toBool());
        QMetaObject::invokeMethod(pie, "dismiss");
        QCOMPARE(pie->property("backTarget").toString(), QString()); // cleared on close
    }

    // Plate ctl-pull: during a pull past the rim the hub names what it acts on
    // (the pie's own name) and says "Release early to cancel".
    void pullHubNamesItsTarget()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController controller: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; controlsAvailable: true }
                function summon(json) { return controller.summonJson(json, 640, 400, PieController.NodeChain, false, true) }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "f", "label": "photos.zip", "items": [
            {"id": "open", "label": "Open", "action": {"type": "t"}},
            {"id": "delete", "label": "Delete", "control": {"type": "pull"}, "action": {"type": "file.trash"}}]}})"))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        // Held (the summon's press) on the pull slice, straight down.
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640), Q_ARG(qreal, 400 + 120));
        QCOMPARE(pie->property("aimedIndex").toInt(), 1);
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("photos.zip"));
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("Release early to cancel"));
        QCOMPARE(pie->property("hubAccessibleDescription").toString(), QStringLiteral("Release early to cancel"));
        // Not held: an aimed pull slice reads as any slice.
        QMetaObject::invokeMethod(pie, "pointerReleased", Q_ARG(qreal, 640), Q_ARG(qreal, 400 + 120));
        QVERIFY(pie->property("open").toBool()); // a release only aims a pull slice
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Delete"));
    }

    // The maintainer's 13:36 build (2026-12-10): after one confirmed Remove
    // through the Table's widget pie, no later pie's Remove would run. As the
    // controls drive it, through PieController: a confirmed or cancelled
    // pull leaves nothing behind, on this controller or another.
    void pullConfirmsAgainAfterAPull()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController a: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; controlsAvailable: true; pullMotionScale: 0 }
                property PieController b: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; controlsAvailable: true; pullMotionScale: 0 }
                function summon(pie) {
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "w", label: "Clock widget", items: [
                        { id: "settings", label: "Settings", action: { type: "t" } },
                        { id: "remove", label: "Remove", control: { type: "pull" }, action: { type: "widget.remove" } }] } }),
                        640, 400, PieController.NodeChain, false, true)
                }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *a = root->property("a").value<QObject *>();
        QObject *b = root->property("b").value<QObject *>();
        QSignalSpy chosenA(a, SIGNAL(activated(QStringList, QString, QVariantMap)));
        QSignalSpy chosenB(b, SIGNAL(activated(QStringList, QString, QVariantMap)));
        const auto summon = [&](QObject *pie) {
            QVariant ok;
            QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QVariant::fromValue(pie))));
            QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        };
        const auto pull = [&](QObject *pie, qreal angle) {
            bool turned = false;
            QMetaObject::invokeMethod(pie, "setPullAngle", Q_RETURN_ARG(bool, turned), Q_ARG(int, 1), Q_ARG(qreal, angle));
            return turned;
        };
        const auto confirm = [&](QObject *pie) {
            bool ran = false;
            QMetaObject::invokeMethod(pie, "confirmPull", Q_RETURN_ARG(bool, ran), Q_ARG(int, 1));
            QMetaObject::invokeMethod(pie, "endPull");
            return ran;
        };
        const auto rotation = [](QObject *pie) {
            return pie->property("levels").toList().value(0).toMap().value(QStringLiteral("rotation")).toReal();
        };
        const auto pullOnce = [&](QObject *pie, QSignalSpy &spy, const char *where) {
            summon(pie);
            QCOMPARE(rotation(pie), 0.0);
            const int before = spy.size();
            QVERIFY2(pull(pie, 200), where);
            QVERIFY2(confirm(pie), where);
            QCOMPARE(spy.size(), before + 1);
            QCOMPARE(spy.last().at(1).toString(), QStringLiteral("widget.remove"));
            QVERIFY2(!pie->property("open").toBool(), where);
        };
        pullOnce(a, chosenA, "first pull");
        pullOnce(a, chosenA, "second pull, same controller");
        pullOnce(b, chosenB, "a pull on another controller");
        pullOnce(a, chosenA, "the first controller again");

        // Released early, then pulled again in the same pie.
        summon(a);
        QVERIFY(pull(a, 120));
        QMetaObject::invokeMethod(a, "endPull");
        QCOMPARE(rotation(a), 0.0);
        QVERIFY(a->property("open").toBool());
        QVERIFY(pull(a, 240));
        QVERIFY(confirm(a));
        QCOMPARE(chosenA.size(), 4);

        // Closed (Esc) mid-pull, then new pies on both controllers.
        summon(a);
        QVERIFY(pull(a, 90));
        QMetaObject::invokeMethod(a, "dismiss");
        QMetaObject::invokeMethod(a, "endPull");
        QCOMPARE(chosenA.size(), 4);
        pullOnce(a, chosenA, "a pull after one cancelled by Esc");
        pullOnce(b, chosenB, "the other controller after a cancel");
    }

    // IN-2 (audit 2026-12-06): a press that becomes another gesture (a
    // touch hold, a second finger) is cancelled. `held` drops at once, so an
    // aimed pull slice no longer reads as a held pull, and nothing runs.
    void pointerCancelledDropsTheHold()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController controller: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; controlsAvailable: true }
                function summon(json) { return controller.summonJson(json, 640, 400, PieController.NodeChain, false, false) }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "f", "label": "photos.zip", "items": [
            {"id": "open", "label": "Open", "action": {"type": "t"}},
            {"id": "delete", "label": "Delete", "control": {"type": "pull"}, "action": {"type": "file.trash"}}]}})"))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        QSignalSpy activated(pie, SIGNAL(activated(QStringList, QString, QVariantMap)));
        QMetaObject::invokeMethod(pie, "pointerPressed", Q_ARG(qreal, 640), Q_ARG(qreal, 400 + 120));
        QVERIFY(pie->property("held").toBool());
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("Release early to cancel"));
        QMetaObject::invokeMethod(pie, "pointerCancelled");
        QVERIFY(!pie->property("held").toBool());
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Delete"));
        // The mouse then hovers the pull slice: not a held pull.
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640), Q_ARG(qreal, 400 + 130));
        QVERIFY(!pie->property("held").toBool());
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Delete"));
        QCOMPARE(activated.count(), 0);
    }

    // A badge (plate nt-history): in the slice map, drawn on the slice, and
    // said after the slice's description.
    void badgeOnASlice()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 800; height: 600; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 400, 300, PieController.NodeChain, false, false) }
                PieController { id: pie; screen: Qt.rect(0, 0, 800, 600); rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "h", "label": "History", "items": [
            {"id": "m", "label": "Messages", "description": "Sam: Dinner at 7?", "badge": "3", "action": {"type": "t"}}, {"id": "f", "label": "Files", "action": {"type": "t"}}]}})"))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        const QVariantList slices = pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList();
        QCOMPARE(slices.at(0).toMap().value(QStringLiteral("badge")).toString(), QStringLiteral("3"));
        QCOMPARE(slices.at(1).toMap().value(QStringLiteral("badge")).toString(), QString());
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        std::function<QList<QQuickItem *>(QQuickItem *, const QString &)> all = [&](QQuickItem *item, const QString &name) {
            QList<QQuickItem *> found;
            if (item->objectName() == name) {
                found << item;
            }
            for (QQuickItem *child : item->childItems()) {
                found << all(child, name);
            }
            return found;
        };
        QTRY_VERIFY(!all(window->contentItem(), QStringLiteral("slice0")).isEmpty());
        QQuickItem *slice0 = all(window->contentItem(), QStringLiteral("slice0")).first();
        const auto badges = all(slice0, QStringLiteral("badge"));
        QCOMPARE(badges.size(), 1);
        QVERIFY(badges.first()->isVisible());
        QCOMPARE(QQmlProperty(slice0, QStringLiteral("Accessible.description"), qmlContext(slice0)).read().toString(), QStringLiteral("Sam: Dinner at 7?, 3"));
        QQuickItem *slice1 = all(window->contentItem(), QStringLiteral("slice1")).first();
        QVERIFY(!all(slice1, QStringLiteral("badge")).first()->isVisible());
    }

    // Rule 4.14 (a tray app's pie): a hub with a status line of its own keeps
    // its title and line, even when every slice is a switch.
    void titledHubKeepsItsTitle()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController controller: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                function summon(json) { return controller.summonJson(json, 640, 400, PieController.NodeChain, false, false) }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "app", "label": "App", "description": "Syncing", "items": [
            {"id": "pause", "label": "Pause sync", "control": {"type": "flip"}}]}})"))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("App"));
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("Syncing"));
    }

    // The Table's walk: a mixed pie (some switches) counts nothing; the flip
    // hint shows while a switch is aimed. Only a pie of switches says "N on".
    void mixedPieCountsNothing()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController controller: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                function summon(json) { return controller.summonJson(json, 640, 400, PieController.NodeChain, false, false) }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "w", "label": "Clock", "description": "Widget", "items": [
            {"id": "configure", "label": "Configure…", "action": {"type": "t"}},
            {"id": "lock", "label": "Lock in place", "control": {"type": "flip"}},
            {"id": "overlay", "label": "Overlay only", "control": {"type": "flip"}, "description": "On the overlay"}]}})"))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Clock")); // no "0 on"
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("Widget"));
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1)); // Configure…
        QCOMPARE(pie->property("hubDescription").toString(), QString());
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1)); // Lock in place: a switch
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Lock in place"));
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("Click to flip"));
        QCOMPARE(pie->property("hubAccessibleDescription").toString(), QStringLiteral("Click to flip"));
        pie->setProperty("input", QStringLiteral("keyboard"));
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("Press Enter to flip"));
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1)); // a switch with its own line keeps it
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("On the overlay"));
    }

    // The geometry and look split (docs/looks.md): PieView draws with the look
    // it is given, hands it the controller and the speed, and falls back to
    // PlaceholderLook; the look only reads, and the pointer is readable.
    // Back from a control in the pie's place (rule 2.7): the controller says
    // restored(), and PlaceholderLook re-blooms the pie (after 200 ms, over
    // 280 ms) while tick-tock-controls folds its own view. A control that
    // finishes closes the pie: no restore.
    // Icons first, fitted to their sector; the label only for a slice with no
    // icon, aimed or not; the hub names the aimed slice (decided 2026-12-04).
    void iconsReplaceLabels()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString png = dir.filePath(QStringLiteral("icon.png"));
        QImage image(32, 32, QImage::Format_ARGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(png));
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 640, 400, PieController.NodeChain, false, false, "test") }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { id: view; anchors.fill: parent; controller: pie; motionScale: 0 }
                property alias view: view
            }
        )", QUrl(QStringLiteral("file:///renderer_icons.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        const QString json = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 1, "menu": {"id": "r", "label": "Root", "items": [
            {"id": "p", "label": "Picture", "icon": "%1", "action": {"type": "t"}},
            {"id": "w", "label": "Words", "action": {"type": "t"}},
            {"id": "n", "label": "Nowhere", "icon": "tick-tock-no-such-icon", "action": {"type": "t"}}]}})").arg(png);
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json)));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QList<QQuickItem *> icons, labels;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
            if (item->objectName() == QLatin1String("sliceIcon")) {
                icons << item;
            } else if (item->objectName() == QLatin1String("sliceLabel")) {
                labels << item;
            }
            for (QQuickItem *child : item->childItems()) {
                walk(child);
            }
        };
        walk(window->contentItem());
        QCOMPARE(icons.size(), 3);
        QCOMPARE(labels.size(), 3);
        const QVariantList slices = pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList();
        QStringList shown;
        for (QQuickItem *l : labels) {
            if (l->isVisible()) {
                shown << l->property("text").toString();
            }
        }
        shown.sort();
        QCOMPARE(shown, (QStringList{QStringLiteral("Nowhere"), QStringLiteral("Words")})); // no label for the icon
        QQuickItem *picture = nullptr;
        for (QQuickItem *i : icons) {
            if (i->property("name").toString() == png) {
                picture = i;
            }
        }
        QVERIFY(picture && picture->isVisible() && picture->property("valid").toBool());
        const double fit = slices.value(0).toMap().value(QStringLiteral("iconSize")).toDouble();
        QVERIFY(fit > 0);
        QVERIFY(picture->width() > 0 && picture->width() <= fit + 1e-9);
        // Aimed: still no label under the icon; the hub has the name.
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        QVERIFY(picture->isVisible());
        for (QQuickItem *l : labels) {
            QVERIFY(!(l->isVisible() && l->property("text").toString() == QLatin1String("Picture")));
        }
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Picture"));
        // slicesContentHidden (the pie-to-search morph): no icons or labels,
        // but the slices themselves (wedges, borders) are still drawn.
        auto *view = root->property("view").value<QObject *>();
        QVERIFY(view && view->setProperty("slicesContentHidden", true));
        for (QQuickItem *i : icons) {
            QVERIFY(!i->isVisible());
        }
        for (QQuickItem *l : labels) {
            QVERIFY(!l->isVisible());
        }
        QVERIFY(picture->parentItem()->isVisible()); // the slice, with its wedge
        // The hub keeps its disc, without its text and icon.
        QQuickItem *hubContent = nullptr;
        std::function<void(QQuickItem *)> findHub = [&](QQuickItem *item) {
            if (item->objectName() == QLatin1String("hubContent")) {
                hubContent = item;
            }
            for (QQuickItem *child : item->childItems()) {
                findHub(child);
            }
        };
        findHub(window->contentItem());
        QVERIFY(hubContent && !hubContent->isVisible() && hubContent->parentItem()->isVisible());
        view->setProperty("slicesContentHidden", false);
        QVERIFY(picture->isVisible());
        QVERIFY(hubContent->isVisible());
    }

    // Icons too small to read (an eight-slice corner fan) show magnified on a
    // pill past the rim, for the aimed slice only, wholly on screen and clear
    // of the hub (decided 2026-12-04).
    void smallIconsPreviewTheAimedSlice()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString png = dir.filePath(QStringLiteral("icon.png"));
        QImage image(32, 32, QImage::Format_ARGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(png));
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 4, 796, PieController.NodeChain, false, false, "test") }
                // The engine's own metrics fit 18.9 px icons in this fan; a
                // theme with a narrower band reaches ~10 px. Tuned up here as a
                // theme would, so the icons count as small.
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; minIconSize: 24; perceivedScale: 1 }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_preview.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QString items;
        for (int i = 0; i < 8; ++i) {
            items += QStringLiteral(R"(%1{"id": "i%2", "label": "Item %2", "icon": "%3", "action": {"type": "t"}})").arg(i ? QStringLiteral(",") : QString()).arg(i).arg(png);
        }
        const QString json = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 1, "menu": {"id": "r", "label": "Root", "items": [%1]}})").arg(items);
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json)));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        const QVariantMap level = pie->property("levels").toList().value(0).toMap();
        QCOMPARE(level.value(QStringLiteral("form")).toInt(), 2); // CornerFan
        const QVariantList slices = level.value(QStringLiteral("slices")).toList();
        QCOMPARE(slices.size(), 8);
        for (const QVariant &v : slices) {
            QVERIFY2(v.toMap().value(QStringLiteral("iconSmall")).toBool(),
                     qPrintable(QString::number(v.toMap().value(QStringLiteral("iconSize")).toDouble())));
        }
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QList<QQuickItem *> pills;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
            if (item->objectName() == QLatin1String("iconPreview")) {
                pills << item;
            }
            for (QQuickItem *child : item->childItems()) {
                walk(child);
            }
        };
        walk(window->contentItem());
        QCOMPARE(pills.size(), 8);
        auto shownCount = [&] {
            int n = 0;
            for (QQuickItem *p : pills) {
                n += p->property("shown").toBool() ? 1 : 0;
            }
            return n;
        };
        QCOMPARE(shownCount(), 0); // nothing aimed, no preview
        const QPointF hub(level.value(QStringLiteral("x")).toDouble(), level.value(QStringLiteral("y")).toDouble());
        const double hubRadius = level.value(QStringLiteral("hubRadius")).toDouble();
        for (int k = 0; k < 8; ++k) {
            QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
            QCOMPARE(shownCount(), 1); // the aimed slice only
            QQuickItem *pill = nullptr;
            for (QQuickItem *p : pills) {
                if (p->property("shown").toBool()) {
                    pill = p;
                }
            }
            QTRY_COMPARE(pill->opacity(), 1.0);
            const QRectF r(pill->mapToScene(QPointF(0, 0)), QSizeF(pill->width(), pill->height()));
            QVERIFY(r.width() >= 28);
            QVERIFY2(QRectF(0, 0, 1280, 800).contains(r), qPrintable(QStringLiteral("slice %1 pill off screen").arg(k)));
            const QPointF c = r.center();
            QVERIFY(std::hypot(c.x() - hub.x(), c.y() - hub.y()) - r.width() / 2 >= hubRadius);
        }
    }

    // A clock-launched fan: summonFanJson's anchorRadius reaches the levels
    // data; the slices start at the apex, the clock is the dead zone, at any
    // pie zoom (the maintainer, 2026-12-04).
    void fanUnderTheClock()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json, under) { return pie.summonFanJson(json, 640, 799, PieController.EdgeFan, 270, true, 30, PieController.NodeChain, true, false, "", 70, under) }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_clock.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString json = QString::fromUtf8(f.readAll());
        for (bool under : {true, false}) {
            QVariant ok;
            QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, under)));
            QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
            for (int step : {0, 1, -2}) { // zoom 1, then larger, then smaller
                if (step) {
                    QMetaObject::invokeMethod(pie, "zoomBy", Q_ARG(int, step));
                }
                const QVariantMap level = pie->property("levels").toList().value(0).toMap();
                QCOMPARE(level.value(QStringLiteral("anchorRadius")).toDouble(), 70.0);
                QCOMPARE(level.value(QStringLiteral("hubRadius")).toDouble(), 70.0);
                QCOMPARE(level.value(QStringLiteral("innerRadius")).toDouble(), under ? 0.0 : 70.0);
            }
            QMetaObject::invokeMethod(pie, "dismiss");
        }
    }

    // The icon bubble at this environment's perceived size (the maintainer,
    // 2026-12-13): its bar, icon, margin and gap grow with the application
    // font (a bigger font or a forced font DPI), follow a font change while
    // the pie is open, and a host may override the scale.
    void bubbleFollowsThePerceivedSize()
    {
        const QFont before = QGuiApplication::font();
        QFont reference = before;
        reference.setPixelSize(13); // 10 pt at 96 DPI, rounded down: scale 1
        QGuiApplication::setFont(reference);
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 640, 796, PieController.NodeChain, false, false, "test") }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_bubble_scale.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QString items;
        for (int i = 0; i < 8; ++i) {
            items += QStringLiteral(R"(%1{"id": "i%2", "label": "Item %2", "icon": "folder", "action": {"type": "t"}})").arg(i ? QStringLiteral(",") : QString()).arg(i);
        }
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok),
                                          Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 1, "menu": {"id": "r", "label": "Root", "items": [%1]}})").arg(items))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        const auto slice0 = [&] {
            return pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList().value(0).toMap();
        };
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("form")).toInt(), 1); // an edge fan
        const double side = slice0().value(QStringLiteral("iconSize")).toDouble();
        QVERIFY2(side > 24 && side < 36, qPrintable(QString::number(side))); // about 35 px
        QCOMPARE(pie->property("perceivedScale").toDouble(), 1.0);
        QVERIFY(!slice0().value(QStringLiteral("iconSmall")).toBool()); // readable at the reference size
        QCOMPARE(slice0().value(QStringLiteral("previewSize")).toDouble(), 28.0);
        QCOMPARE(pie->property("previewMargin").toDouble(), 6.0);

        // Text half as large again (15 pt at 96 DPI, or 10 pt at 144 DPI):
        // the same icon is now small beside it, and the bubble grows too.
        QFont large = reference;
        large.setPixelSize(20);
        QGuiApplication::setFont(large);
        QCOMPARE(pie->property("perceivedScale").toDouble(), 1.5);
        QVERIFY(slice0().value(QStringLiteral("iconSmall")).toBool());
        QCOMPARE(slice0().value(QStringLiteral("previewSize")).toDouble(), 42.0);
        QCOMPARE(pie->property("previewMargin").toDouble(), 9.0);

        // A font set in points is read at the screen's logical DPI (where a
        // forced font DPI reaches Qt): 15 pt at 96 DPI is 20 px, 1.5 again.
        QFont points = reference;
        points.setPointSizeF(15);
        QGuiApplication::setFont(points);
        const qreal dpi = QGuiApplication::primaryScreen()->logicalDotsPerInch();
        QCOMPARE(pie->property("perceivedScale").toDouble(), std::clamp(15 * dpi / 72 / (10.0 * 96 / 72), 1.0, 3.0));
        QGuiApplication::setFont(large);

        // A host's own scale wins; reset reads the font again.
        pie->setProperty("perceivedScale", 1.0);
        QVERIFY(!slice0().value(QStringLiteral("iconSmall")).toBool());
        QVERIFY(pie->metaObject()->property(pie->metaObject()->indexOfProperty("perceivedScale")).reset(pie));
        QCOMPARE(pie->property("perceivedScale").toDouble(), 1.5);
        QGuiApplication::setFont(before);
    }

    // The preview's sizes are on-screen px, not scaled by zoom: a small pie's
    // icons are the small ones, a large pie's are not, and the preview icon
    // stays 28 px (corrected 2026-12-04).
    void previewSizesAreOnScreen()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 4, 796, PieController.NodeChain, false, false, "test") }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; perceivedScale: 1 }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_preview_zoom.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QString items;
        for (int i = 0; i < 8; ++i) {
            items += QStringLiteral(R"(%1{"id": "i%2", "label": "Item %2", "icon": "folder", "action": {"type": "t"}})").arg(i ? QStringLiteral(",") : QString()).arg(i);
        }
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok),
                                          Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 1, "menu": {"id": "r", "label": "Root", "items": [%1]}})").arg(items))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        auto check = [&](bool expectSmall) {
            const QVariantList slices = pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList();
            for (const QVariant &v : slices) {
                const QVariantMap s = v.toMap();
                const double side = s.value(QStringLiteral("iconSize")).toDouble();
                QCOMPARE(s.value(QStringLiteral("iconSmall")).toBool(), side < 24); // the bar since 2026-12-13
                QCOMPARE(s.value(QStringLiteral("iconSmall")).toBool(), expectSmall);
                QCOMPARE(s.value(QStringLiteral("previewSize")).toDouble(), 28.0);
            }
        };
        for (int i = 0; i < 20 && pie->property("zoom").toDouble() > 0.5 + 1e-9; ++i) {
            QMetaObject::invokeMethod(pie, "zoomBy", Q_ARG(int, -1));
        }
        QCOMPARE(pie->property("zoom").toDouble(), 0.5);
        check(true); // about 9.5 px: too small to read
        for (int i = 0; i < 40 && pie->property("zoom").toDouble() < 2.0 - 1e-9; ++i) {
            QMetaObject::invokeMethod(pie, "zoomBy", Q_ARG(int, 1));
        }
        QVERIFY(pie->property("zoom").toDouble() >= 2.0); // the notches step past it
        check(false); // about 38 px
    }

    // Rule 1.3: an aimed app previews its icon in the hub; other items do not.
    void hubPreviewsAnAimedApp()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 640, 400, PieController.NodeChain, false, false, "test") }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_hub_app.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        const QString json = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "r", "label": "Root", "items": [
            {"id": "d", "label": "Dolphin", "icon": "org.kde.dolphin", "kind": "app", "appId": "org.kde.dolphin", "action": {"type": "t"}},
            {"id": "s", "label": "Settings", "icon": "configure", "action": {"type": "t"}},
            {"id": "p", "label": "Printers", "icon": "printer", "appId": "org.example.Printers", "action": {"type": "t"}}]}})");
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json)));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        const QVariantList slices = pie->property("levels").toList().value(0).toMap().value(QStringLiteral("slices")).toList();
        QCOMPARE(slices.value(0).toMap().value(QStringLiteral("app")).toBool(), true);
        QCOMPARE(slices.value(1).toMap().value(QStringLiteral("app")).toBool(), false);
        // The app each slice starts, for the look's icon (appId).
        QCOMPARE(slices.value(0).toMap().value(QStringLiteral("appId")).toString(), QStringLiteral("org.kde.dolphin"));
        QCOMPARE(slices.value(1).toMap().value(QStringLiteral("appId")).toString(), QString());
        QCOMPARE(slices.value(2).toMap().value(QStringLiteral("appId")).toString(), QStringLiteral("org.example.Printers"));
        QCOMPARE(pie->property("levels").toList().value(0).toMap().value(QStringLiteral("appId")).toString(), QString());
        QVERIFY(!pie->property("hubIsApp").toBool()); // nothing aimed
        QCOMPARE(pie->property("hubAppId").toString(), QString());
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        QVERIFY(pie->property("hubIsApp").toBool());
        QCOMPARE(pie->property("hubIcon").toString(), QStringLiteral("org.kde.dolphin"));
        QCOMPARE(pie->property("hubAppId").toString(), QStringLiteral("org.kde.dolphin"));
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Dolphin"));
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        QVERIFY(!pie->property("hubIsApp").toBool()); // Settings: no icon in the hub
        QCOMPARE(pie->property("hubAppId").toString(), QString());
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        QVERIFY(!pie->property("hubIsApp").toBool()); // Printers starts an app but is no app slice
        QCOMPARE(pie->property("hubAppId").toString(), QStringLiteral("org.example.Printers"));
    }

    void restoredPieReblooms()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 640, 400, PieController.ChildRing, false, false, "test") }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); controlsAvailable: true; rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 1 }
            }
        )", QUrl(QStringLiteral("file:///renderer_restore.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QFile f(QStringLiteral(EXAMPLE_CONTROLS));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QString::fromUtf8(f.readAll()))));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(window);
        // Repeater delegates are not QObject children: walk the item tree.
        std::function<QQuickItem *(QQuickItem *, const std::function<bool(QQuickItem *)> &)> find =
            [&](QQuickItem *item, const std::function<bool(QQuickItem *)> &match) -> QQuickItem * {
            if (match(item)) {
                return item;
            }
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = find(child, match)) {
                    return found;
                }
            }
            return nullptr;
        };
        QQuickItem *level = find(window->contentItem(), [](QQuickItem *i) {
            return i->objectName() == QLatin1String("level0");
        });
        QQuickItem *look = find(window->contentItem(), [](QQuickItem *i) {
            return i->property("regrowMs").isValid();
        });
        QVERIFY(look);
        // The approved regrow (looks spec, effects.submenuBloom).
        QCOMPARE(look->property("regrowDelayMs").toInt(), 200);
        QCOMPARE(look->property("regrowMs").toInt(), 280);
        QVERIFY(level);
        QTRY_COMPARE(level->opacity(), 1.0); // the first bloom

        QSignalSpy restored(pie, SIGNAL(restored()));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 0)); // Volume: a dial in the pie's place
        QVERIFY(pie->property("controlActive").toBool());
        QCOMPARE(restored.size(), 0);
        {
            // The control knows the slice that opened it: Back's orbit starts there.
            const QVariantList lv = pie->property("levels").toList();
            QCOMPARE(lv.size(), 2);
            const QVariantMap parent = lv.value(0).toMap(), control = lv.value(1).toMap();
            const QVariantMap volume = parent.value(QStringLiteral("slices")).toList().value(0).toMap();
            const double angle = control.value(QStringLiteral("openedFromAngle")).toDouble();
            QCOMPARE(angle, std::fmod(volume.value(QStringLiteral("center")).toDouble() + 360, 360));
            const double mid = (std::max(parent.value(QStringLiteral("innerRadius")).toDouble(), parent.value(QStringLiteral("hubRadius")).toDouble())
                                + parent.value(QStringLiteral("radius")).toDouble()) / 2;
            const double rad = angle * M_PI / 180;
            QVERIFY(std::abs(control.value(QStringLiteral("openedFromX")).toDouble() - (parent.value(QStringLiteral("x")).toDouble() + mid * std::sin(rad))) < 1e-6);
            QVERIFY(std::abs(control.value(QStringLiteral("openedFromY")).toDouble() - (parent.value(QStringLiteral("y")).toDouble() - mid * std::cos(rad))) < 1e-6);
            QCOMPARE(parent.value(QStringLiteral("openedFromAngle")).toDouble(), -1.0); // the root
        }
        // A new level leaves the earlier ones' items alone (no rebuild, no
        // second bloom of the parent).
        QVERIFY(find(window->contentItem(), [](QQuickItem *i) { return i->objectName() == QLatin1String("level0"); }) == level);
        QCOMPARE(level->opacity(), 1.0);
        QMetaObject::invokeMethod(pie, "back");
        QVERIFY(!pie->property("controlActive").toBool());
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(restored.size(), 1);
        // The same level item (delegates live as long as their level) starts
        // again from nothing, then grows back.
        QVERIFY(find(window->contentItem(), [](QQuickItem *i) { return i->objectName() == QLatin1String("level0"); }) == level);
        QTRY_VERIFY(level->opacity() < 0.01);
        QTRY_COMPARE(level->opacity(), 1.0);

        // A control that finishes closes the pie: nothing is restored.
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 0));
        QVERIFY(pie->property("controlActive").toBool());
        QMetaObject::invokeMethod(pie, "done");
        QVERIFY(!pie->property("open").toBool());
        QCOMPARE(restored.size(), 1);
    }

    // Screen readers (decided 2026-12-01, docs/accessibility.md): levels are
    // popup menus, slices menu items with their description, flip slices
    // checkable, dimmed slices disabled, the aimed slice selected and focused.
    void slicesFollowTheAccessibilityConvention()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                function summon(json) { return pie.summonJson(json, 640, 400, PieController.NodeChain, false, false) }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        const QString json = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "s", "label": "Status", "items": [
            {"id": "vol", "label": "Volume", "description": "56%", "action": {"type": "t"}},
            {"id": "mute", "label": "Mute", "control": {"type": "flip"}, "checked": true},
            {"id": "net", "label": "Network", "action": {"type": "t"}}]}})");
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json)));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());

        const auto attached = [](QQuickItem *item, const char *name) {
            return QQmlProperty(item, QLatin1String("Accessible.") + QLatin1String(name), qmlContext(item)).read();
        };
        // The item named `name` (a slice or a level), searched in the visual tree.
        std::function<QQuickItem *(QQuickItem *, const QString &)> named = [&](QQuickItem *item, const QString &name) -> QQuickItem * {
            if (qmlContext(item) && attached(item, "name").toString() == name && attached(item, "role").toInt() != 0) {
                return item;
            }
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = named(child, name)) {
                    return found;
                }
            }
            return nullptr;
        };
        QQuickItem *level = named(window->contentItem(), QStringLiteral("Status"));
        QVERIFY(level);
        QCOMPARE(attached(level, "role").toInt(), int(QAccessible::PopupMenu));
        QQuickItem *volume = named(window->contentItem(), QStringLiteral("Volume"));
        QVERIFY(volume);
        QCOMPARE(attached(volume, "role").toInt(), int(QAccessible::MenuItem));
        QCOMPARE(attached(volume, "description").toString(), QStringLiteral("56%"));
        QVERIFY(!attached(volume, "checkable").toBool());
        QVERIFY(!attached(volume, "focused").toBool());
        QQuickItem *mute = named(window->contentItem(), QStringLiteral("Mute"));
        QVERIFY(mute);
        QVERIFY(attached(mute, "checkable").toBool());
        QVERIFY(attached(mute, "checked").toBool());

        // Aimed: selected and focused. Dimmed: disabled.
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        QVERIFY(attached(volume, "focused").toBool());
        QVERIFY(attached(volume, "selected").toBool());
        QVERIFY(volume->isEnabled());
        bool dimmed = false;
        QMetaObject::invokeMethod(pie, "setEnabled", Q_RETURN_ARG(bool, dimmed), Q_ARG(QStringList, QStringList{QStringLiteral("net")}), Q_ARG(bool, false));
        QVERIFY(dimmed);
        QQuickItem *network = named(window->contentItem(), QStringLiteral("Network"));
        QVERIFY(network);
        QVERIFY(!network->isEnabled());
    }

    // Plan 7.1, second pass (2026-12-11): the surfaces added since 12-06
    // follow the same convention. The classic list's rows are menu items as
    // slices are, a radio group's current choice included (LW-38); a
    // rotating pull turns the ring but changes no role, name or aim, and
    // announces nothing while it turns.
    void newSurfacesFollowTheAccessibilityConvention()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                property alias view: pieView
                function summon(json, form) { return pie.summonJson(json, 640, 400, PieController.NodeChain, false, false, "", form) }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; controlsAvailable: true; pullMotionScale: 0 }
                PieView { id: pieView; anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        auto *look = root->property("view").value<QQuickItem *>()->property("lookItem").value<QQuickItem *>();
        QVERIFY(look);
        const auto summon = [&](const QString &json, const QString &form) {
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, form));
            return ok.toBool();
        };
        const auto attached = [](QQuickItem *item, const char *name) {
            return QQmlProperty(item, QLatin1String("Accessible.") + QLatin1String(name), qmlContext(item)).read();
        };
        std::function<QQuickItem *(QQuickItem *, const QString &)> named = [&](QQuickItem *item, const QString &name) -> QQuickItem * {
            const int role = qmlContext(item) ? attached(item, "role").toInt() : 0;
            if (item->isVisible() && (role == QAccessible::MenuItem || role == QAccessible::PopupMenu) && attached(item, "name").toString() == name
                && !attached(item, "ignored").toBool()) {
                return item;
            }
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = named(child, name)) {
                    return found;
                }
            }
            return nullptr;
        };

        // The classic list (rule 2.41).
        const QString menu = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "s", "label": "Sort", "description": "By name", "items": [
            {"id": "name", "label": "Name", "checked": true, "action": {"type": "t"}},
            {"id": "date", "label": "Date", "action": {"type": "t"}},
            {"id": "hidden", "label": "Show hidden", "control": {"type": "flip"}},
            {"gap": true},
            {"id": "size", "label": "Size", "enabled": false, "action": {"type": "t"}}]}})");
        QVERIFY2(summon(menu, QStringLiteral("list")), qPrintable(pie->property("lastError").toString()));
        QVERIFY(pie->property("listForm").toBool());
        QQuickItem *list = named(window->contentItem(), QStringLiteral("Sort"));
        QVERIFY(list);
        QCOMPARE(attached(list, "role").toInt(), int(QAccessible::PopupMenu));
        QCOMPARE(attached(list, "description").toString(), QStringLiteral("By name"));
        QQuickItem *byName = named(window->contentItem(), QStringLiteral("Name"));
        QVERIFY(byName);
        QCOMPARE(attached(byName, "role").toInt(), int(QAccessible::MenuItem));
        QVERIFY(attached(byName, "checkable").toBool()); // a radio group's current choice
        QVERIFY(attached(byName, "checked").toBool());
        QQuickItem *byDate = named(window->contentItem(), QStringLiteral("Date"));
        QVERIFY(byDate);
        QVERIFY(!attached(byDate, "checkable").toBool());
        QQuickItem *hidden = named(window->contentItem(), QStringLiteral("Show hidden"));
        QVERIFY(hidden);
        QVERIFY(attached(hidden, "checkable").toBool());
        QVERIFY(!attached(hidden, "checked").toBool());
        QQuickItem *bySize = named(window->contentItem(), QStringLiteral("Size"));
        QVERIFY(bySize);
        QVERIFY(!bySize->isEnabled()); // dimmed: disabled
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        QVERIFY(attached(byName, "focused").toBool());
        QVERIFY(attached(byName, "selected").toBool());
        QMetaObject::invokeMethod(pie, "dismiss");
        QVERIFY(!pie->property("open").toBool());

        // The rotating pull (decision 17 refined).
        const QString files = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "files", "label": "Files", "items": [
            {"id": "open", "label": "Open", "action": {"type": "t"}},
            {"id": "copy", "label": "Copy", "action": {"type": "t"}},
            {"id": "delete", "label": "Delete", "action": {"type": "t"}, "control": {"type": "pull"}},
            {"id": "rename", "label": "Rename", "action": {"type": "t"}}]}})");
        QVERIFY2(summon(files, QString()), qPrintable(pie->property("lastError").toString()));
        QSignalSpy announced(look, SIGNAL(announced(QString)));
        for (int i = 0; i < 8 && pie->property("aimedIndex").toInt() != 2; ++i) {
            QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        }
        QCOMPARE(pie->property("aimedIndex").toInt(), 2);
        QVERIFY(announced.count() > 0);
        QCOMPARE(announced.last().first().toString(), QStringLiteral("Delete"));
        const int heard = announced.count();
        QQuickItem *del = named(window->contentItem(), QStringLiteral("Delete"));
        QVERIFY(del);
        for (const qreal angle : {150.0, 100.0, 60.0, 10.0, 300.0}) {
            bool turned = false;
            QVERIFY(QMetaObject::invokeMethod(pie, "setPullAngle", Q_RETURN_ARG(bool, turned), Q_ARG(int, 2), Q_ARG(qreal, angle)));
            QVERIFY(turned);
            QCOMPARE(attached(del, "role").toInt(), int(QAccessible::MenuItem));
            QCOMPARE(attached(del, "name").toString(), QStringLiteral("Delete"));
            QVERIFY(attached(del, "focused").toBool());
            QVERIFY(attached(del, "selected").toBool());
        }
        QMetaObject::invokeMethod(pie, "endPull");
        QVERIFY(attached(del, "focused").toBool());
        QCOMPARE(announced.count(), heard); // the turn alone says nothing
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // home-search fades the pie to opacity 0 under its search overlay and
    // keeps it running: screen readers must not find its slices meanwhile
    // (Phase 7 pass, 2026-12-12). Qt reads only an item's own opacity, so
    // the view hides its look's stage instead.
    void aFadedPieIsNotVisibleToScreenReaders()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                property alias view: pieView
                function summon() {
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "h", label: "Home", items: [
                        { id: "a", label: "Apps", action: { type: "t" } }, { id: "f", label: "Files", action: { type: "t" } }] } }),
                        640, 400, PieController.NodeChain, true, false)
                }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { id: pieView; anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        auto *view = root->property("view").value<QQuickItem *>();
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok)));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        auto *look = view->property("lookItem").value<QQuickItem *>();
        QVERIFY(look);
        std::function<QQuickItem *(QQuickItem *)> find = [&](QQuickItem *item) -> QQuickItem * {
            if (item->objectName() == QStringLiteral("slice0")) {
                return item;
            }
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = find(child)) {
                    return found;
                }
            }
            return nullptr;
        };
        QQuickItem *slice = find(look);
        QVERIFY(slice);
        QVERIFY(slice->isVisible());
        view->setOpacity(0.4); // on its way out: still seen
        QVERIFY(slice->isVisible());
        view->setOpacity(0);
        QVERIFY(!slice->isVisible());
        QVERIFY(!look->isVisible());
        QVERIFY(pie->property("open").toBool()); // still open, still running
        view->setOpacity(1);
        QVERIFY(slice->isVisible());
    }

    // Hosts wait for the look's close motion (the context-pies walk: Ember's
    // close and selection flash were never seen): PieView.closing from
    // closed() until the look is done, then closeFinished(reason).
    void pieViewWaitsForTheCloseMotion()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Item {
                width: 800; height: 600
                property alias controller: pie
                property alias view: pieView
                property int finished: 0
                property int lastReason: -1
                property var lookKind: "placeholder"
                function summon() {
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 1,
                        menu: { id: "r", label: "R", items: [{ id: "a", label: "A", action: { type: "t" } }] } }), 400, 300, PieController.NodeChain, false, false)
                }
                PieController { id: pie; screen: Qt.rect(0, 0, 800, 600); rememberZoom: false }
                PieView {
                    id: pieView; anchors.fill: parent; controller: pie
                    onCloseFinished: (reason) => { parent.finished++; parent.lastReason = reason }
                }
                // A look that says when its motion is done (and how long it may take).
                property Component signalling: Component {
                    Item {
                        required property PieController controller
                        property int closeMs: 1500
                        signal closeDone()
                        Connections { target: controller; function onClosed(r) { done.start() } }
                        Timer { id: done; interval: 150; onTriggered: closeDone() }
                    }
                }
                // A look that only says how long its motion takes.
                property Component timed: Component {
                    Item { required property PieController controller; property int closeMs: 300 }
                }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QObject *view = root->property("view").value<QObject *>();
        const auto summon = [&] {
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok));
            QVERIFY(ok.toBool());
        };

        // PlaceholderLook has no close motion: finished at once, on the next turn.
        summon();
        QMetaObject::invokeMethod(pie, "dismiss");
        QVERIFY(view->property("closing").toBool());
        QVERIFY(!pie->property("open").toBool()); // the pie itself is closed already
        QTRY_COMPARE(root->property("finished").toInt(), 1);
        QCOMPARE(root->property("lastReason").toInt(), 2); // Dismissed
        QVERIFY(!view->property("closing").toBool());

        // A look that signals: waited for, not its whole closeMs.
        view->setProperty("look", root->property("signalling"));
        summon();
        QMetaObject::invokeMethod(pie, "dismiss");
        QTest::qWait(60);
        QCOMPARE(root->property("finished").toInt(), 1);
        QVERIFY(view->property("closing").toBool());
        QTRY_COMPARE_WITH_TIMEOUT(root->property("finished").toInt(), 2, 1000);

        // A look that only declares closeMs: waited for that long.
        view->setProperty("look", root->property("timed"));
        summon();
        QMetaObject::invokeMethod(pie, "dismiss");
        QTest::qWait(120);
        QCOMPARE(root->property("finished").toInt(), 2);
        QTRY_COMPARE_WITH_TIMEOUT(root->property("finished").toInt(), 3, 1500);

        // Summoned again during the motion: no closeFinished, the surface stays.
        summon();
        QMetaObject::invokeMethod(pie, "dismiss");
        QTest::qWait(50);
        summon();
        QVERIFY(!view->property("closing").toBool());
        QTest::qWait(500);
        QCOMPARE(root->property("finished").toInt(), 3);
        QVERIFY(pie->property("open").toBool());
    }

    // Audit F-04: one pie swaps for another in place. The leaving pie closes
    // with Swap (through PieView's closeFinished as any close); the one that
    // takes its place was summoned with swapIn, reads swappedIn while open,
    // and swapIn applies to that one summon only.
    void swapOutAndSwapIn()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Item {
                width: 800; height: 600
                property alias leaving: a
                property alias coming: b
                property int finished: 0
                property int lastReason: -1
                function summon(c) {
                    return c.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 1,
                        menu: { id: "r", label: "R", items: [{ id: "a", label: "A", action: { type: "t" } }] } }), 400, 300, PieController.NodeChain, false, false)
                }
                PieController { id: a; screen: Qt.rect(0, 0, 800, 600); rememberZoom: false }
                PieController { id: b; screen: Qt.rect(0, 0, 800, 600); rememberZoom: false }
                PieView {
                    anchors.fill: parent; controller: a; motionScale: 0
                    onCloseFinished: (reason) => { parent.finished++; parent.lastReason = reason }
                }
                PieView { anchors.fill: parent; controller: b; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *a = root->property("leaving").value<QObject *>();
        QObject *b = root->property("coming").value<QObject *>();
        const auto summon = [&](QObject *c) {
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QVariant::fromValue(c)));
            QVERIFY(ok.toBool());
        };
        summon(a);
        QVERIFY(!a->property("swappedIn").toBool());
        QSignalSpy closed(a, SIGNAL(closed(CloseReason)));
        QSignalSpy activated(a, SIGNAL(activated(QStringList, QString, QVariantMap)));
        QMetaObject::invokeMethod(a, "swapOut");
        QVERIFY(!a->property("open").toBool());
        QCOMPARE(closed.count(), 1);
        QCOMPARE(closed.first().first().toInt(), 3); // Swap
        QCOMPARE(activated.count(), 0);
        QTRY_COMPARE(root->property("finished").toInt(), 1);
        QCOMPARE(root->property("lastReason").toInt(), 3);

        b->setProperty("swapIn", true);
        summon(b);
        QVERIFY(b->property("open").toBool());
        QVERIFY(b->property("swappedIn").toBool());
        QVERIFY(!b->property("swapIn").toBool()); // one summon only
        QMetaObject::invokeMethod(b, "dismiss");
        QVERIFY(!b->property("swappedIn").toBool()); // closed
        summon(b);
        QVERIFY(!b->property("swappedIn").toBool()); // the next summon blooms
    }

    // Audit LW-08: a parent node's name goes on the side clear of the chain,
    // never under the next pie: below the node when the submenu went up,
    // above it when the submenu went down.
    void nodeLabelAvoidsTheNextPie()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                property alias view: view
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { id: view; anchors.fill: parent; controller: pie; motionScale: 0 }
                function summon() {
                    const sub = [{ id: "x", label: "X", action: { type: "t" } }];
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 1, menu: { id: "r", label: "Downloads — Dolphin", items: [
                        { id: "a", label: "A", items: sub }, { id: "b", label: "B", items: sub },
                        { id: "c", label: "C", items: sub }, { id: "d", label: "D", items: sub }] } }), 640, 400, PieController.NodeChain, false, false)
                }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        auto *view = root->property("view").value<QQuickItem *>();
        for (const qreal dy : {-100.0, 100.0}) { // slice "a" up, then slice "c" down
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok));
            QVERIFY(ok.toBool());
            QMetaObject::invokeMethod(pie, "pointerPressed", Q_ARG(qreal, 640), Q_ARG(qreal, 400 + dy));
            QMetaObject::invokeMethod(pie, "pointerReleased", Q_ARG(qreal, 640), Q_ARG(qreal, 400 + dy));
            const QVariantList levels = pie->property("levels").toList();
            QCOMPARE(levels.size(), 2);
            const QVariantMap node = levels.at(0).toMap();
            const QVariantMap child = levels.at(1).toMap();
            QCOMPARE(node.value(QStringLiteral("nodeLabelAngle")).toReal(), dy < 0 ? 180.0 : 0.0);
            const QPointF childCentre(child.value(QStringLiteral("x")).toReal(), child.value(QStringLiteral("y")).toReal());
            const qreal r = child.value(QStringLiteral("radius")).toReal();
            QQuickItem *text = nullptr;
            for (QQuickItem *i : itemsNamed(view->property("lookItem").value<QQuickItem *>(), QStringLiteral("nodeLabel"))) {
                if (i->isVisible()) {
                    text = i;
                }
            }
            QVERIFY(text);
            QCOMPARE(text->property("text").toString(), QStringLiteral("Downloads — Dolphin"));
            // The name's box lies wholly outside the child's disc.
            const QRectF box(text->x(), text->y(), text->width(), text->height());
            for (const QPointF corner : {box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight()}) {
                QVERIFY2(QLineF(corner, childCentre).length() > r, qPrintable(QStringLiteral("dy %1").arg(dy)));
            }
            QMetaObject::invokeMethod(pie, "dismiss");
        }
    }

    // Notifications' NT-38 (audit 2026-12-06): a held press on a pill opens
    // the notification fan (an edge fan anchored on the pill's top edge, not
    // hubless, held); the release over a slice must choose it. The engine
    // does, with notifications' exact summon, so the cause is outside it.
    void heldAnchoredFanChoosesOnRelease()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController controller: PieController { screen: Qt.rect(0, 0, 1366, 768); rememberZoom: false; controlsAvailable: true }
                function summon(json) {
                    return controller.summonFanJson(json, 700, 600, PieController.EdgeFan, 270, false, -1, PieController.NodeChain, false, true, "notification")
                }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QSignalSpy activated(pie, SIGNAL(activated(QStringList, QString, QVariantMap)));
        QVariant ok;
        QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "n", "label": "Sam", "items": [
            {"id": "copy", "label": "Copy", "action": {"type": "copy"}}, {"id": "reply", "label": "Reply", "action": {"type": "reply"}},
            {"id": "mute", "label": "Mute", "action": {"type": "mute"}}]}})")));
        QVERIFY2(ok.toBool(), qPrintable(pie->property("lastError").toString()));
        QVERIFY(pie->property("held").toBool());
        // Copy is the first slice of the fan (left, 270 to 330): moves, then the release there.
        for (int k = 1; k <= 5; ++k) {
            QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 700 - 20.0 * k), Q_ARG(qreal, 600 - 8.0 * k));
        }
        QCOMPARE(pie->property("aimedIndex").toInt(), 0);
        QMetaObject::invokeMethod(pie, "pointerReleased", Q_ARG(qreal, 600), Q_ARG(qreal, 560));
        QCOMPARE(activated.count(), 1);
        QCOMPARE(activated.first().at(1).toString(), QStringLiteral("copy"));
        QVERIFY(!pie->property("open").toBool());
    }

    // Audit TH-02: the host's mute reaches a look that declares soundMuted.
    void soundMutedReachesTheLook()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Item {
                width: 400; height: 300
                property alias view: view
                PieController { id: pie; rememberZoom: false }
                PieView {
                    id: view; anchors.fill: parent; controller: pie
                    look: Component { Item { required property PieController controller; property bool soundMuted: false } }
                }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *view = root->property("view").value<QObject *>();
        QObject *look = view->property("lookItem").value<QObject *>();
        QVERIFY(look);
        QVERIFY(!look->property("soundMuted").toBool());
        view->setProperty("soundMuted", true);
        QVERIFY(look->property("soundMuted").toBool());
        view->setProperty("soundMuted", false);
        QVERIFY(!look->property("soundMuted").toBool());
    }

    // A rehearsal (docs/one-pie.md) is drawn but not heard: the look is muted
    // before it opens and until the next summon, and nothing is announced.
    void aRehearsalIsNotHeard()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Item {
                id: root
                width: 400; height: 300
                property alias controller: pie
                property alias mutedView: muted
                property alias plainView: plain
                property var heard: []
                function summon() {
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "h", label: "Home", items: [
                        { id: "a", label: "Apps", action: { type: "t" } }, { id: "f", label: "Files", action: { type: "t" } }] } }),
                        200, 150, PieController.NodeChain, true, false)
                }
                PieController { id: pie; screen: Qt.rect(0, 0, 400, 300); rememberZoom: false; recordDims: false }
                PieView {
                    id: muted; anchors.fill: parent; controller: pie
                    // As ThemedLook plays: "open" on the first change, "cancel" on closed().
                    look: Component {
                        Item {
                            id: player
                            required property PieController controller
                            property bool soundMuted: false
                            property bool wasOpen: false
                            function play(name) { if (!soundMuted) root.heard.push(name) }
                            Connections {
                                target: player.controller
                                function onChanged() {
                                    if (player.controller.open && !player.wasOpen) player.play("open")
                                    player.wasOpen = player.controller.open
                                }
                                function onClosed() { player.play("cancel") }
                            }
                        }
                    }
                }
                PieView { id: plain; anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QObject *mutedLook = root->property("mutedView").value<QObject *>()->property("lookItem").value<QObject *>();
        QObject *plainLook = root->property("plainView").value<QObject *>()->property("lookItem").value<QObject *>();
        QVERIFY(mutedLook && plainLook);
        QSignalSpy announced(plainLook, SIGNAL(announced(QString)));
        const auto summon = [&] {
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok));
            return ok.toBool();
        };
        const auto heard = [&] {
            return root->property("heard").toStringList();
        };

        pie->setProperty("rehearsal", true);
        QVERIFY(!mutedLook->property("soundMuted").toBool()); // from the summon on
        QVERIFY(summon());
        QVERIFY(mutedLook->property("soundMuted").toBool());
        QCOMPARE(plainLook->property("levelsNow").toList().size(), 1); // drawn all the same
        pie->setProperty("rehearsal", false); // a host done with it, before it closes
        QMetaObject::invokeMethod(pie, "dismiss");
        QCOMPARE(heard(), QStringList());
        QCOMPARE(announced.count(), 0);

        // The first real summon is heard and announced as ever.
        QVERIFY(summon());
        QVERIFY(!mutedLook->property("soundMuted").toBool());
        QVERIFY(announced.count() > 0);
        QCOMPARE(announced.last().first().toString(), QStringLiteral("Home"));
        QMetaObject::invokeMethod(pie, "dismiss");
        QCOMPARE(heard(), (QStringList{QStringLiteral("open"), QStringLiteral("cancel")}));
    }

    // Each change of what is aimed is announced exactly once: a pie opening,
    // a slice aimed, a submenu opening, Back, and the pie opening again. On
    // Qt 6.11 an opening pie, an opening submenu and Back were said twice.
    void eachChangeIsAnnouncedOnce()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Item {
                width: 1280; height: 800
                property alias controller: pie
                property alias view: pieView
                function summon() {
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "h", label: "Home", items: [
                        { id: "a", label: "Apps", items: [
                            { id: "m", label: "Mail", action: { type: "t" } }, { id: "n", label: "Notes", action: { type: "t" } }] },
                        { id: "f", label: "Files", action: { type: "t" } }] } }),
                        640, 400, PieController.NodeChain, true, false)
                }
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; recordDims: false }
                PieView { id: pieView; anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        QObject *look = root->property("view").value<QObject *>()->property("lookItem").value<QObject *>();
        QVERIFY(look);
        QSignalSpy announced(look, SIGNAL(announced(QString)));
        const auto said = [&] {
            QStringList out;
            for (const QList<QVariant> &call : std::as_const(announced)) {
                out << call.first().toString();
            }
            announced.clear();
            return out;
        };
        const auto summon = [&] {
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok));
            return ok.toBool();
        };
        const QStringList home{QStringLiteral("Home")}, apps{QStringLiteral("Apps")}, mail{QStringLiteral("Mail")};
        for (int round = 0; round < 2; ++round) { // the first opening, and one after a close
            QVERIFY(summon());
            QCOMPARE(said(), home);
            QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
            QCOMPARE(said(), apps);
            QMetaObject::invokeMethod(pie, "select"); // the submenu, named as its slice
            QCOMPARE(said(), apps);
            QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
            QCOMPARE(said(), mail);
            QMetaObject::invokeMethod(pie, "back");
            QCOMPARE(said(), apps);
            QMetaObject::invokeMethod(pie, "dismiss");
            QCOMPARE(said(), QStringList());
        }
    }

    // Audit PE-07, PE-08, PE-14, PE-16 and the controls' note on the pull's
    // hub line: the placeholder look's words come from the engine's
    // catalogue; the aim is announced once, not on every live value; icons
    // and the hub sit on whole pixels; labels fit their sector; the hub's
    // line takes two lines before it elides.
    void placeholderLookDetails()
    {
        QTemporaryDir dir;
        QImage icon(32, 32, QImage::Format_ARGB32);
        icon.fill(Qt::darkCyan);
        const QString iconFile = dir.filePath(QStringLiteral("i.png"));
        QVERIFY(icon.save(iconFile));
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                property alias view: view
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false; controlsAvailable: true }
                PieView { id: view; anchors.fill: parent; controller: pie; motionScale: 0 }
                function summon(json, x, y, held) { return pie.summonJson(json, x, y, PieController.NodeChain, false, held) }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        auto *view = root->property("view").value<QQuickItem *>();
        auto *look = view->property("lookItem").value<QQuickItem *>();
        QVERIFY(look);
        const auto summon = [&](const QString &json, qreal x, qreal y, bool held) {
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, json), Q_ARG(QVariant, x), Q_ARG(QVariant, y), Q_ARG(QVariant, held));
            return ok.toBool();
        };
        // By the visual tree: Repeater delegates are not QObject children of the look.
        std::function<void(QQuickItem *, const QString &, QList<QQuickItem *> &)> walk = [&](QQuickItem *item, const QString &name, QList<QQuickItem *> &out) {
            if (item->objectName() == name && item->isVisible()) {
                out << item;
            }
            for (QQuickItem *child : item->childItems()) {
                walk(child, name, out);
            }
        };
        const auto visibleNamed = [&](const QString &name) {
            QList<QQuickItem *> out;
            walk(look, name, out);
            return out;
        };

        // PE-07: the pane's name is the engine's translated word.
        QCOMPARE(pie->property("accessibleName").toString(), QStringLiteral("Pie menu"));
        QCOMPARE(QQmlProperty(look, QStringLiteral("Accessible.name"), qmlContext(look)).read().toString(), QStringLiteral("Pie menu"));
        QString back;
        QMetaObject::invokeMethod(pie, "backTo", Q_RETURN_ARG(QString, back), Q_ARG(QString, QStringLiteral("Files")));
        QCOMPARE(back, QStringLiteral("Back to Files"));

        // PE-14: a hub at half pixels still puts icons and the hub on whole ones.
        const QString withIcons = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "d", "label": "Downloads", "items": [
            {"id": "dl", "label": "Download", "icon": "%1", "description": "56%", "action": {"type": "t"}},
            {"id": "b", "label": "B", "icon": "%1", "action": {"type": "t"}}, {"id": "c", "label": "C", "icon": "%1", "action": {"type": "t"}}]}})").arg(iconFile);
        QSignalSpy announced(look, SIGNAL(announced(QString)));
        QVERIFY(summon(withIcons, 640.5, 400.5, false));
        const auto icons = visibleNamed(QStringLiteral("sliceIcon"));
        QCOMPARE(icons.size(), 3);
        for (QQuickItem *i : icons) {
            QCOMPARE(i->x(), std::round(i->x()));
            QCOMPARE(i->y(), std::round(i->y()));
        }
        QQuickItem *hubContent = visibleNamed(QStringLiteral("hubContent")).value(0);
        QVERIFY(hubContent);
        QQuickItem *hub = hubContent->parentItem();
        QCOMPARE(hub->x(), std::round(hub->x()));
        QCOMPARE(hub->y(), std::round(hub->y()));

        // PE-08: aiming announces once; the aimed item's live line changing
        // only updates the pane's description.
        const int before = announced.count();
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640.5), Q_ARG(qreal, 400.5 - 100)); // slice "dl", up
        QCOMPARE(pie->property("aimedIndex").toInt(), 0);
        QCOMPARE(announced.count(), before + 1);
        QCOMPARE(announced.last().first().toString(), QStringLiteral("Download, 56%"));
        bool ok = false;
        QMetaObject::invokeMethod(pie, "setDescription", Q_RETURN_ARG(bool, ok), Q_ARG(QStringList, {QStringLiteral("dl")}), Q_ARG(QString, QStringLiteral("57%")), Q_ARG(QVariant, QVariant()));
        QVERIFY(ok);
        QMetaObject::invokeMethod(pie, "setDescription", Q_RETURN_ARG(bool, ok), Q_ARG(QStringList, {QStringLiteral("dl")}), Q_ARG(QString, QStringLiteral("58%")), Q_ARG(QVariant, QVariant()));
        QCOMPARE(announced.count(), before + 1);
        QCOMPARE(QQmlProperty(look, QStringLiteral("Accessible.description"), qmlContext(look)).read().toString(), QStringLiteral("58%"));
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640.5 + 100), Q_ARG(qreal, 400.5 + 60)); // another slice
        QCOMPARE(announced.count(), before + 2);
        QMetaObject::invokeMethod(pie, "dismiss");

        // PE-16: in an eight-slice corner fan no label is wider than its sector's chord.
        QString eight = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 1, "menu": {"id": "f", "label": "Places", "items": [)");
        const QStringList names{QStringLiteral("Documents"), QStringLiteral("Pictures"), QStringLiteral("Music"), QStringLiteral("Downloads"),
                                QStringLiteral("Videos"), QStringLiteral("Volume"), QStringLiteral("Desktop"), QStringLiteral("Templates")};
        for (int k = 0; k < names.size(); ++k) {
            eight += QStringLiteral(R"(%1{"id": "i%2", "label": "%3", "action": {"type": "t"}})").arg(k ? QStringLiteral(",") : QString()).arg(k).arg(names[k]);
        }
        eight += QStringLiteral("]}}");
        QVERIFY(summon(eight, 5, 795, false));
        const QVariantMap fan = pie->property("levels").toList().value(0).toMap();
        QCOMPARE(fan.value(QStringLiteral("form")).toInt(), 2); // CornerFan
        const auto labels = visibleNamed(QStringLiteral("sliceLabel"));
        QCOMPARE(labels.size(), 8);
        for (QQuickItem *l : labels) {
            QVERIFY2(l->property("contentWidth").toReal() <= l->property("chord").toReal() + 0.5,
                     qPrintable(l->property("text").toString()));
        }
        QMetaObject::invokeMethod(pie, "dismiss");

        // The pull's hub line at 1x: wrapped, not elided.
        QVERIFY(summon(QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "q", "label": "Quick", "items": [
            {"id": "open", "label": "Open", "action": {"type": "t"}},
            {"id": "delete", "label": "Delete", "control": {"type": "pull"}, "action": {"type": "file.trash"}}]}})"), 640, 400, true));
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640), Q_ARG(qreal, 400 + 120));
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("Release early to cancel"));
        QQuickItem *line = visibleNamed(QStringLiteral("hubDescription")).value(0);
        QVERIFY(line);
        QVERIFY(!line->property("truncated").toBool());
        QVERIFY(line->property("lineCount").toInt() <= 3);
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // Audit LW-14: the hub offers Home only where the host opens it. By
    // default that is when something is connected to homeRequested; a host
    // may say so itself with homeEnabled.
    void hubOffersHomeOnlyWithAHandler()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property int homes: 0
                property PieController bare: PieController { screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                property PieController handled: PieController {
                    screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false
                    onHomeRequested: (x, y) => homes++
                }
                function summon(c) {
                    return c.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 1,
                        menu: { id: "t", label: "Table", items: [{ id: "a", label: "A", action: { type: "t" } }, { id: "b", label: "B", action: { type: "t" } }] } }), 640, 400, PieController.NodeChain, false, false)
                }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *bare = root->property("bare").value<QObject *>();
        QObject *handled = root->property("handled").value<QObject *>();
        // Summons, leaves the hub and comes back, and clicks it; says whether
        // the hub read Home (false when the summon failed: summoned is false).
        bool summoned = false;
        const auto hoverHubAndClick = [&](QObject *pie) {
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QVariant::fromValue(pie)));
            summoned = ok.toBool();
            QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640 + 200), Q_ARG(qreal, 400));
            QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 640), Q_ARG(qreal, 400));
            const bool aimed = pie->property("hubAimed").toBool();
            QMetaObject::invokeMethod(pie, "pointerPressed", Q_ARG(qreal, 640), Q_ARG(qreal, 400));
            QMetaObject::invokeMethod(pie, "pointerReleased", Q_ARG(qreal, 640), Q_ARG(qreal, 400));
            return aimed;
        };
        QVERIFY(!bare->property("homeEnabled").toBool());
        QVERIFY(!hoverHubAndClick(bare));
        QVERIFY(summoned);
        QCOMPARE(bare->property("hubLabel").toString(), QStringLiteral("Table")); // never "Home"
        QMetaObject::invokeMethod(bare, "dismiss");

        QVERIFY(handled->property("homeEnabled").toBool());
        QVERIFY(hoverHubAndClick(handled));
        QCOMPARE(root->property("homes").toInt(), 1);
        QMetaObject::invokeMethod(handled, "dismiss");

        // The host's word wins: off with a handler, on without one.
        handled->setProperty("homeEnabled", false);
        QVERIFY(!hoverHubAndClick(handled));
        QCOMPARE(root->property("homes").toInt(), 1);
        QMetaObject::invokeMethod(handled, "dismiss");
        bare->setProperty("homeEnabled", true);
        QSignalSpy bareHome(bare, SIGNAL(homeRequested(qreal, qreal)));
        QVERIFY(hoverHubAndClick(bare));
        QCOMPARE(bareHome.count(), 1);
        QMetaObject::invokeMethod(bare, "dismiss");
        // A reset goes back to the default: connected (the spy), so on.
        const QMetaProperty p = bare->metaObject()->property(bare->metaObject()->indexOfProperty("homeEnabled"));
        QVERIFY(p.reset(bare));
        QVERIFY(bare->property("homeEnabled").toBool());
    }

    // Audit PE-09: metrics.commitDistance follows the screen's density, so
    // a binding on it updates.
    void metricsNotifyDensityChanges()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController controller: PieController { rememberZoom: false; pixelsPerMillimetre: 4 }
                readonly property real commit: controller.metrics.commitDistance
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        const qreal mm = pie->property("metrics").toMap().value(QStringLiteral("commitDistanceMm")).toReal();
        QCOMPARE(root->property("commit").toReal(), mm * 4);
        pie->setProperty("pixelsPerMillimetre", 10.0);
        QCOMPARE(root->property("commit").toReal(), mm * 10);
    }

    // XC-1 (the maintainer's decision, 2026-12-08): in a corner fan the hub
    // is cut to the quarter on screen; PlaceholderLook keeps its text inside
    // the box the engine gives, on screen, at all four corners.
    void cornerHubTextStaysVisible()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                property alias view: view
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800); rememberZoom: false }
                PieView { id: view; anchors.fill: parent; controller: pie; motionScale: 0 }
                function summon(x, y) {
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 1, menu: { id: "h", label: "Home", items: [
                        { id: "a", label: "A", action: { type: "t" } }, { id: "b", label: "B", action: { type: "t" } }] } }), x, y, PieController.NodeChain, false, false)
                }
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QObject *pie = root->property("controller").value<QObject *>();
        auto *view = root->property("view").value<QQuickItem *>();
        std::function<QQuickItem *(QQuickItem *, const QString &)> find = [&](QQuickItem *item, const QString &name) -> QQuickItem * {
            if (item->objectName() == name && item->isVisible()) {
                return item;
            }
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = find(child, name)) {
                    return found;
                }
            }
            return nullptr;
        };
        for (const QPointF at : {QPointF(5, 5), QPointF(1275, 5), QPointF(1275, 795), QPointF(5, 795)}) {
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, at.x()), Q_ARG(QVariant, at.y()));
            QVERIFY(ok.toBool());
            const QVariantMap level = pie->property("levels").toList().value(0).toMap();
            QCOMPARE(level.value(QStringLiteral("form")).toInt(), 2); // CornerFan
            const QPointF apex(level.value(QStringLiteral("x")).toReal(), level.value(QStringLiteral("y")).toReal());
            QVERIFY(apex.x() == 0 || apex.x() == 1280);
            QVERIFY(apex.y() == 0 || apex.y() == 800);
            QQuickItem *content = find(view, QStringLiteral("hubContent"));
            QVERIFY(content);
            QCOMPARE(content->width(), level.value(QStringLiteral("hubTextWidth")).toReal());
            QTRY_VERIFY(content->height() > 0); // the Column lays out its text on the next polish
            const QRectF box = content->mapRectToItem(view, QRectF(0, 0, content->width(), content->height()));
            QVERIFY2(QRectF(0, 0, 1280, 800).contains(box),
                     qPrintable(QStringLiteral("summoned at %1,%2: text box %3,%4 %5x%6, engine's box centre %7,%8")
                                    .arg(at.x()).arg(at.y()).arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height())
                                    .arg(level.value(QStringLiteral("hubTextX")).toReal()).arg(level.value(QStringLiteral("hubTextY")).toReal())));
            QQuickItem *label = find(view, QStringLiteral("hubLabel"));
            QVERIFY(label);
            QVERIFY(label->width() <= content->width()); // elided to the box, never past it
            QMetaObject::invokeMethod(pie, "dismiss");
        }
    }

    // LW-11: hosts read the slice-arc floor and ask for the fan form.
    void fanFormForFromQml()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController controller: PieController { rememberZoom: false }
                readonly property real minArc: controller.metrics.minSliceArc
                readonly property int seven: controller.fanFormFor(7)
                readonly property int five: controller.fanFormFor(5)
                readonly property int three: controller.fanFormFor(3)
            }
        )", QUrl(QStringLiteral("file:///renderer_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        QCOMPARE(root->property("minArc").toReal(), 30.0);
        QCOMPARE(root->property("seven").toInt(), 0); // Full
        QCOMPARE(root->property("five").toInt(), 1); // EdgeFan
        QCOMPARE(root->property("three").toInt(), 2); // CornerFan
    }

    void pieViewHostsTheLookItIsGiven()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: pie
                property alias view: view
                property alias plain: plain
                function summon(json, x, y) { return pie.summonJson(json, x, y, PieController.NodeChain, false, false) }
                property Component custom: Component {
                    Item {
                        objectName: "customLook"
                        required property PieController controller
                        property real motionScale: 1
                        // What a look reads: the laid-out slices and the pointer.
                        readonly property int sliceCount: controller.levels.length > 0 ? controller.levels[0].slices.length : 0
                        readonly property point pointer: controller.pointer
                    }
                }
                PieController { id: pie; screen: Qt.rect(100, 50, 1280, 800) }
                PieView { id: view; anchors.fill: parent; controller: pie; motionScale: 0.5 }
                PieView { id: plain; anchors.fill: parent; controller: pie }
            }
        )", QUrl(QStringLiteral("file:///renderer_look_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *view = root->property("view").value<QQuickItem *>();
        auto *plain = root->property("plain").value<QQuickItem *>();
        QObject *pie = root->property("controller").value<QObject *>();
        QVERIFY(view && plain && pie);

        // No look: the engine's placeholder.
        auto *placeholder = view->property("lookItem").value<QQuickItem *>();
        QVERIFY(placeholder);
        QVERIFY(QString::fromLatin1(placeholder->metaObject()->className()).startsWith(QLatin1String("PlaceholderLook")));
        QCOMPARE(placeholder->property("motionScale").toReal(), 0.5);

        // A look of one's own replaces it and gets the controller and the speed.
        view->setProperty("look", root->property("custom"));
        auto *custom = view->property("lookItem").value<QQuickItem *>();
        QVERIFY(custom);
        QCOMPARE(custom->objectName(), QStringLiteral("customLook"));
        QCOMPARE(custom->property("controller").value<QObject *>(), pie);
        QCOMPARE(custom->property("motionScale").toReal(), 0.5);
        QCOMPARE(custom->width(), view->width());
        view->setProperty("motionScale", 2.0);
        QCOMPARE(custom->property("motionScale").toReal(), 2.0);
        // The placeholder it replaced is gone (deleted later).
        QTRY_VERIFY(view->childItems().size() == 1);

        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QString::fromUtf8(f.readAll())),
                                          Q_ARG(QVariant, 740), Q_ARG(QVariant, 450)));
        QVERIFY(ok.toBool());
        QCOMPARE(custom->property("sliceCount").toInt(), 3);
        // Icons and previews are in the levels' coordinates too (audit PE-05).
        {
            const QVariantMap level = pie->property("levels").toList().value(0).toMap();
            const qreal x = level.value(QStringLiteral("x")).toReal(), y = level.value(QStringLiteral("y")).toReal();
            QCOMPARE(x, 640.0);
            for (const QVariant &v : level.value(QStringLiteral("slices")).toList()) {
                const QVariantMap s = v.toMap();
                const qreal a = qDegreesToRadians(s.value(QStringLiteral("center")).toReal());
                const qreal r = s.value(QStringLiteral("iconRadius")).toReal();
                QVERIFY(qAbs(s.value(QStringLiteral("iconX")).toReal() - (x + r * std::sin(a))) < 0.01);
                QVERIFY(qAbs(s.value(QStringLiteral("iconY")).toReal() - (y - r * std::cos(a))) < 0.01);
                const qreal px = s.value(QStringLiteral("previewX")).toReal(), py = s.value(QStringLiteral("previewY")).toReal();
                QVERIFY2(px >= 0 && px <= 1280 && py >= 0 && py <= 800, qPrintable(QStringLiteral("%1,%2").arg(px).arg(py)));
            }
        }
        // The pointer is in the levels' coordinates: the screen's origin is subtracted.
        QCOMPARE(custom->property("pointer").toPointF(), QPointF(640, 400));
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, 740 + 300), Q_ARG(qreal, 450 + 170));
        QCOMPARE(custom->property("pointer").toPointF(), QPointF(940, 570));
        QCOMPARE(pie->property("aimedIndex").toInt(), 1);
        // A position that is not a number moves neither the aim nor the hand.
        QMetaObject::invokeMethod(pie, "pointerMoved", Q_ARG(qreal, qQNaN()), Q_ARG(qreal, 450));
        QCOMPARE(custom->property("pointer").toPointF(), QPointF(940, 570));
        QCOMPARE(pie->property("aimedIndex").toInt(), 1);

        // Clearing the look brings the placeholder back.
        view->setProperty("look", QVariant::fromValue<QQmlComponent *>(nullptr));
        auto *again = view->property("lookItem").value<QQuickItem *>();
        QVERIFY(again);
        QVERIFY(QString::fromLatin1(again->metaObject()->className()).startsWith(QLatin1String("PlaceholderLook")));
    }

private:
    QQmlEngine m_engine;
};

QTEST_MAIN(RendererTest)
#include "renderer_test.moc"
