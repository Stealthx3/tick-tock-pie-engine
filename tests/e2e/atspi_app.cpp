// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A pie on a real Wayland surface for the AT-SPI end-to-end check (plan task
// 7.1; docs/accessibility.md). It opens a pie with plain, described, flip and
// busy slices, prints "ready", then aims at each slice in turn every 400 ms so
// the walker can hear the announcements. Run it in the nested KWin with an
// accessibility bus: tests/e2e/run-atspi.sh.

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QTimer>

#include <cstdio>

int main(int argc, char **argv)
{
    qputenv("QT_LINUX_ACCESSIBILITY_ALWAYS_ON", "1");
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ticktock-atspi-pie"));
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    engine.loadData(R"(
        import QtQuick
        import org.ticktock.pieengine
        Window {
            id: window
            width: 1000; height: 700; visible: true
            title: "Tick-Tock AT-SPI pie"
            property alias controller: pie
            PieController { id: pie; screen: Qt.rect(0, 0, 1000, 700); rememberZoom: false; controlsAvailable: true }
            PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            Component.onCompleted: {
                const ok = pie.summonJson(JSON.stringify({
                    format: "org.ticktock.menu", version: 2,
                    menu: { id: "status", label: "Status", description: "4 on", items: [
                        { id: "volume", label: "Volume", description: "56%", action: { type: "t" } },
                        { id: "mute", label: "Mute", control: { type: "flip" }, checked: true },
                        { id: "wifi", label: "Wi-Fi", description: "…", accessibleDescription: "", items: [ { id: "scan", label: "Searching…", busy: true } ] },
                        { id: "off", label: "Airplane mode", enabled: false, action: { type: "t" } },
                        { gap: true }
                    ] }
                }), 500, 350, PieController.NodeChain, false, false)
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
