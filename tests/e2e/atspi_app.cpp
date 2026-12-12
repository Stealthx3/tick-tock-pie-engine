// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A pie on a real Wayland surface for the AT-SPI end-to-end check (plan task
// 7.1; docs/accessibility.md). It opens a pie with plain, described, flip and
// busy slices, prints "ready", then aims at each slice in turn every 400 ms so
// the walker can hear the announcements. Run it in the nested KWin with an
// accessibility bus: tests/e2e/run-atspi.sh.
//
// `atspi_app list` opens the same menu as the classic list (rule 2.41).
// `atspi_app pull` puts a pull slice, "Erase", in the gap's place, aims it,
// and turns the ring under it as a rotating pull does (decision 17 refined),
// then ends the pull: the walker checks that nothing else is announced.
// `atspi_app faded` opens the pie in a view faded to opacity 0, as home-search
// does under its search overlay: nothing of it may read as showing.

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTimer>

#include <cstdio>

int main(int argc, char **argv)
{
    qputenv("QT_LINUX_ACCESSIBILITY_ALWAYS_ON", "1");
    const QByteArray mode = argc > 1 ? QByteArray(argv[1]) : QByteArray();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ticktock-atspi-pie"));
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    engine.rootContext()->setContextProperty(QStringLiteral("e2eMode"), QString::fromLatin1(mode));
    engine.loadData(R"(
        import QtQuick
        import org.ticktock.pieengine
        Window {
            id: window
            width: 1000; height: 700; visible: true
            title: "Tick-Tock AT-SPI pie"
            property alias controller: pie
            PieController { id: pie; screen: Qt.rect(0, 0, 1000, 700); rememberZoom: false; controlsAvailable: true }
            // `faded`: the host fades the pie out (home-search under its overlay).
            PieView { anchors.fill: parent; controller: pie; motionScale: 0; opacity: e2eMode === "faded" ? 0 : 1 }
            Component.onCompleted: {
                const ok = pie.summonJson(JSON.stringify({
                    format: "org.ticktock.menu", version: 2,
                    menu: { id: "status", label: "Status", description: "4 on", items: [
                        { id: "volume", label: "Volume", description: "56%", action: { type: "t" } },
                        { id: "mute", label: "Mute", control: { type: "flip" }, checked: true },
                        { id: "wifi", label: "Wi-Fi", description: "…", accessibleDescription: "", items: [ { id: "scan", label: "Searching…", busy: true } ] },
                        { id: "off", label: "Airplane mode", enabled: false, action: { type: "t" } },
                        e2eMode === "pull" ? { id: "erase", label: "Erase", control: { type: "pull" }, action: { type: "t" } } : { gap: true }
                    ] }
                }), 500, 350, PieController.NodeChain, false, false, "", e2eMode === "list" ? "list" : "")
                console.log("summon", ok, pie.lastError)
            }
        }
    )", QUrl(QStringLiteral("file:///atspi_app.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    QObject *pie = engine.rootObjects().first()->property("controller").value<QObject *>();
    std::printf("ready\n");
    std::fflush(stdout);
    if (mode == "pull") {
        // Aim Erase (the fifth slice), then turn the ring under it.
        auto *turner = new QTimer(&app);
        int turns = 0;
        QObject::connect(turner, &QTimer::timeout, &app, [&] {
            if (turns == 0) {
                for (int i = 0; i < 10 && pie->property("aimedIndex").toInt() != 4; ++i) {
                    QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
                }
            } else if (turns <= 16) {
                bool turned = false;
                QMetaObject::invokeMethod(pie, "setPullAngle", Q_RETURN_ARG(bool, turned), Q_ARG(int, 4), Q_ARG(qreal, qreal(turns * 22 % 360)));
                if (!turned) {
                    std::printf("setPullAngle refused\n");
                    std::fflush(stdout);
                }
            } else {
                QMetaObject::invokeMethod(pie, "endPull");
                turner->stop();
            }
            ++turns;
        });
        QTimer::singleShot(2500, &app, [turner] { turner->start(200); });
        return app.exec();
    }
    // Aim at each slice in turn, so the aim is announced.
    auto *stepper = new QTimer(&app);
    int steps = 0;
    QObject::connect(stepper, &QTimer::timeout, &app, [&] {
        QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        if (++steps >= 8) {
            stepper->stop();
        }
    });
    QTimer::singleShot(2500, &app, [stepper] { stepper->start(400); });
    return app.exec();
}
