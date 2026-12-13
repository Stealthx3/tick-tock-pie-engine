// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The pie at a fractional scale (the workstation's 1.25 screen beside a 1.0
// one, 2026-12-13). Run with QT_SCALE_FACTOR set (1.25, 1.5, 1.75; ctest runs
// all three): the window renders at that device pixel ratio, and what was
// drawn is measured in device pixels. Every slice has the same angular width,
// its borders are anti-aliased, the hub sits on the wedges' centre, and the
// hub's text is anti-aliased.

#include <QImage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTest>

#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

namespace
{
double lum(QRgb p)
{
    return 0.2126 * qRed(p) + 0.7152 * qGreen(p) + 0.0722 * qBlue(p);
}

// Bilinear luminance at a device-pixel position.
double sample(const QImage &img, double x, double y)
{
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const double fx = x - x0, fy = y - y0;
    const auto at = [&](int i, int j) {
        return lum(img.pixel(std::clamp(i, 0, img.width() - 1), std::clamp(j, 0, img.height() - 1)));
    };
    return at(x0, y0) * (1 - fx) * (1 - fy) + at(x0 + 1, y0) * fx * (1 - fy) + at(x0, y0 + 1) * (1 - fx) * fy + at(x0 + 1, y0 + 1) * fx * fy;
}
} // namespace

class FractionalScaleTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    }

    void slicesAreEvenAndSmooth_data()
    {
        QTest::addColumn<int>("count");
        for (int n : {5, 6, 7, 8}) {
            QTest::addRow("%d slices", n) << n;
        }
    }

    void slicesAreEvenAndSmooth()
    {
        QFETCH(int, count);
        QQmlComponent component(&m_engine);
        // A screen offset like the workstation's (the 1.25 screen starts at
        // x 1920) and a summon point between pixels, as a pointer gives it.
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1100; height: 900; visible: true; color: Qt.rgba(0.11, 0.15, 0.2, 1) // no hash sign: moc reads it as a directive here
                property alias controller: pie
                function summon(n) {
                    const items = []
                    for (let i = 0; i < n; ++i) items.push({ id: "s" + i, label: "Slice " + (i + 1), action: { type: "t" } })
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "m", label: "Even", items: items } }),
                                          1920 + 550.4, 450.6, PieController.NodeChain, false, false)
                }
                property alias view: pieView
                PieController { id: pie; screen: Qt.rect(1920, 0, 1100, 900); rememberZoom: false; recordDims: false }
                PieView { id: pieView; anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///fractionalscale_test.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const qreal dpr = window->devicePixelRatio();
        const QByteArray wanted = qgetenv("QT_SCALE_FACTOR");
        if (!wanted.isEmpty()) {
            QCOMPARE(dpr, qreal(wanted.toDouble()));
        }
        QObject *pie = root->property("controller").value<QObject *>();
        // The look snaps to the window's device pixels: it must know them.
        // (Qt 6.8 reads a window's devicePixelRatio as undefined in QML, and
        // every snap was NaN: Debian 13's CI leg, pins round 28.)
        auto *look = root->property("view").value<QQuickItem *>()->property("lookItem").value<QQuickItem *>();
        QVERIFY(look);
        QCOMPARE(look->property("dpr").toReal(), dpr);
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, count)));
        QVERIFY(ok.toBool());
        const QVariantMap level = pie->property("levels").toList().value(0).toMap();
        const double cx = level.value(QStringLiteral("x")).toDouble() * dpr, cy = level.value(QStringLiteral("y")).toDouble() * dpr;
        const double rim = level.value(QStringLiteral("radius")).toDouble(), hub = level.value(QStringLiteral("hubRadius")).toDouble();
        QTest::qWait(100);
        const QImage img = window->grabWindow();
        QCOMPARE(img.width(), qRound(1100 * dpr));
        if (const QByteArray out = qgetenv("TICKTOCK_FRACTIONAL_SNAPSHOT"); !out.isEmpty()) {
            img.save(QString::fromLocal8Bit(out) + QStringLiteral("-%1.png").arg(count));
        }

        // Around a circle between the labels and the rim, find each slice
        // border near the angle the engine gives it (robust to how a renderer
        // anti-aliases: OpenGL on the Dell, Qt Quick's software backend in CI).
        const double r = (0.25 * (rim + hub) / 2 + 0.75 * rim) * dpr;
        const QVariantList slices = level.value(QStringLiteral("slices")).toList();
        QCOMPARE(int(slices.size()), count);
        const auto at = [&](double deg) {
            const double a = deg * M_PI / 180;
            return sample(img, cx + r * std::sin(a), cy - r * std::cos(a));
        };
        const double step = 0.05;
        const double pixel = 180.0 / M_PI / r; // degrees per device pixel at r
        double worst = 0, weakest = 1e9;
        std::vector<double> found;
        for (const QVariant &v : slices) {
            const QVariantMap sl = v.toMap();
            const double from = sl.value(QStringLiteral("from")).toDouble(), to = sl.value(QStringLiteral("to")).toDouble();
            // The engine's own angles are even.
            QVERIFY2(std::abs((to - from) - 360.0 / count) < 1e-6, "the engine's slices are not even");
            // The slice's fill: the median across its middle half.
            std::vector<double> inside;
            for (double d = from + (to - from) * 0.25; d <= from + (to - from) * 0.75; d += step) {
                inside.push_back(at(d));
            }
            std::nth_element(inside.begin(), inside.begin() + inside.size() / 2, inside.end());
            const double fill = inside[inside.size() / 2];
            // Within a quarter slice of the border at `from`: where it is drawn,
            // the centre of mass of what differs from the fill.
            const double window = std::min(4.0, (to - from) / 4);
            double peak = 0, mass = 0, moment = 0;
            for (double d = from - window; d <= from + window; d += step) {
                peak = std::max(peak, std::abs(at(d) - fill));
            }
            for (double d = from - window; d <= from + window; d += step) {
                const double w = std::abs(at(d) - fill);
                if (w > 0.3 * peak) {
                    mass += w;
                    moment += w * (d - from);
                }
            }
            weakest = std::min(weakest, peak);
            const double offset = mass > 0 ? moment / mass : 1e9;
            found.push_back(from + offset);
            worst = std::max(worst, std::abs(offset));
        }
        QVERIFY2(weakest > 12, qPrintable(QStringLiteral("a slice border is missing (contrast %1)").arg(weakest)));
        // Every border is drawn where the engine put it, within a pixel and a
        // half at that radius: the slices on screen are as even as its angles.
        QVERIFY2(worst <= 1.5 * pixel, qPrintable(QStringLiteral("a border is %1 degrees off (a pixel is %2)").arg(worst).arg(pixel)));

        // A border is anti-aliased: across it, more than two levels between
        // fill and line.
        std::set<int> levels;
        for (double d = found[0] - 2; d <= found[0] + 2; d += step) {
            levels.insert(int(std::round(at(d))));
        }
        QVERIFY2(levels.size() > 3, qPrintable(QStringLiteral("%1 grey levels across a border").arg(levels.size())));

        // The hub sits on the wedges' centre: its outline crosses the four
        // axes at the same distance, within a device pixel.
        const auto edge = [&](double dx, double dy) {
            // From inside the hub outward, the first strong change.
            const double base = sample(img, cx + dx * hub * 0.5 * dpr, cy + dy * hub * 0.5 * dpr);
            for (double t = hub * 0.5 * dpr; t < hub * 1.3 * dpr; t += 0.05) {
                if (std::abs(sample(img, cx + dx * t, cy + dy * t) - base) > 25) {
                    return t;
                }
            }
            return -1.0;
        };
        // Away from the label at the hub's centre: diagonals.
        const double s = std::sqrt(0.5);
        const double e1 = edge(s, s), e2 = edge(-s, -s), e3 = edge(s, -s), e4 = edge(-s, s);
        QVERIFY(e1 > 0 && e2 > 0 && e3 > 0 && e4 > 0);
        QVERIFY2(std::abs(e1 - e2) <= 1.5 && std::abs(e3 - e4) <= 1.5,
                 qPrintable(QStringLiteral("hub off centre: %1 %2 / %3 %4 device px").arg(e1).arg(e2).arg(e3).arg(e4)));

        // The hub's text ("Even") is anti-aliased, not a two-tone bitmap:
        // between the hub's fill and the darkest ink, several levels. (A
        // system with no fonts, such as the CI container, draws no text: then
        // there is nothing to check.)
        std::vector<double> box;
        for (int y = int(cy - 8 * dpr); y < int(cy + 8 * dpr); ++y) {
            for (int x = int(cx - 20 * dpr); x < int(cx + 20 * dpr); ++x) {
                box.push_back(lum(img.pixel(x, y)));
            }
        }
        std::vector<double> sortedBox = box;
        std::nth_element(sortedBox.begin(), sortedBox.begin() + sortedBox.size() / 2, sortedBox.end());
        const double hubFill = sortedBox[sortedBox.size() / 2];
        double ink = 0;
        for (double v : box) {
            ink = std::max(ink, std::abs(v - hubFill));
        }
        // Qt Quick's software backend (CI's container: no GPU, a fallback
        // font, no fontconfig anti-aliasing) draws text two-tone; the
        // workstation and the Dell render with OpenGL, where it must not be.
        const bool software = window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
        if (ink < 40) {
            qWarning("no text drawn in the hub (no fonts?): its anti-aliasing is not checked");
        } else if (software) {
            qWarning("software renderer: the hub text's anti-aliasing is not checked");
        } else {
            std::set<int> between;
            for (double v : box) {
                const double t = std::abs(v - hubFill) / ink;
                if (t > 0.1 && t < 0.9) {
                    between.insert(int(t * 10));
                }
            }
            QVERIFY2(between.size() >= 4, qPrintable(QStringLiteral("%1 levels between fill and ink in the hub text").arg(between.size())));
        }
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // The icon bubble is the same at every display scale (2026-12-13): sizes
    // are logical px, which the scale already makes the same perceived size.
    // A corner fan's narrow slices (about 19 px icons, above the old 16 px
    // bar) now get it at the reference text size; an edge fan's (about 35 px)
    // do not.
    void bubbleIsTheSameAtEveryScale()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            Window {
                width: 1100; height: 900; visible: true
                property alias controller: pie
                function summon(x, y) {
                    const items = []
                    for (let i = 0; i < 8; ++i) items.push({ id: "s" + i, label: "Slice " + (i + 1), icon: "folder", action: { type: "t" } })
                    return pie.summonJson(JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "m", label: "Bubble", items: items } }),
                                          1920 + x, y, PieController.NodeChain, false, false, "test")
                }
                PieController { id: pie; screen: Qt.rect(1920, 0, 1100, 900); rememberZoom: false; recordDims: false; perceivedScale: 1 }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
            }
        )", QUrl(QStringLiteral("file:///fractionalscale_bubble.qml")));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QObject *pie = root->property("controller").value<QObject *>();
        const auto open = [&](qreal x, qreal y) {
            QMetaObject::invokeMethod(pie, "dismiss");
            QVariant ok;
            QMetaObject::invokeMethod(root.data(), "summon", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, x), Q_ARG(QVariant, y));
            return pie->property("levels").toList().value(0).toMap();
        };
        const QVariantMap corner = open(4, 4);
        QCOMPARE(corner.value(QStringLiteral("form")).toInt(), 2); // CornerFan
        for (const QVariant &v : corner.value(QStringLiteral("slices")).toList()) {
            const double side = v.toMap().value(QStringLiteral("iconSize")).toDouble();
            QVERIFY2(side > 16 && side < 24, qPrintable(QString::number(side)));
            QVERIFY(v.toMap().value(QStringLiteral("iconSmall")).toBool()); // no bubble before (side over 16)
            QCOMPARE(v.toMap().value(QStringLiteral("previewSize")).toDouble(), 28.0);
        }
        const QVariantMap edge = open(550, 896);
        QCOMPARE(edge.value(QStringLiteral("form")).toInt(), 1); // EdgeFan
        for (const QVariant &v : edge.value(QStringLiteral("slices")).toList()) {
            QVERIFY(!v.toMap().value(QStringLiteral("iconSmall")).toBool());
        }
        QMetaObject::invokeMethod(pie, "dismiss");
    }

private:
    QQmlEngine m_engine;
};

QTEST_MAIN(FractionalScaleTest)
#include "fractionalscale_test.moc"
