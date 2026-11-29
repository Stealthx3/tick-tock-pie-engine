// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The renderer module loads, PieView draws what the controller lays out, and
// the controller turns intents into activated() with the item's action.

#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

class RendererTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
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
                PieController { id: pie; screen: Qt.rect(0, 0, 1280, 800) }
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
        QCOMPARE(pie->property("levels").toList().size(), 1);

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

        QSignalSpy activated(pie, SIGNAL(activated(QStringList, QString, QVariantMap)));
        QMetaObject::invokeMethod(pie, "pointerPressed", Q_ARG(qreal, 640 + 300), Q_ARG(qreal, 400 + 170));
        QMetaObject::invokeMethod(pie, "pointerReleased", Q_ARG(qreal, 640 + 300), Q_ARG(qreal, 400 + 170));
        QCOMPARE(activated.size(), 1);
        QCOMPARE(activated.at(0).at(1).toString(), QStringLiteral("window.activate"));
        QCOMPARE(activated.at(0).at(2).toMap().value(QStringLiteral("window")).toString(), QStringLiteral("41aa"));
        QVERIFY(!pie->property("open").toBool());
    }

private:
    QQmlEngine m_engine;
};

QTEST_MAIN(RendererTest)
#include "renderer_test.moc"
