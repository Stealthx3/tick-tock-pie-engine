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
#include <QQuickWindow>
#include <QTest>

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
                PieController { id: pie; screen: Qt.rect(1920, 0, 1100, 900); rememberZoom: false; recordDims: false }
                PieView { anchors.fill: parent; controller: pie; motionScale: 0 }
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

        // Around a circle between the labels and the rim: the slice borders.
        const double r = (0.25 * (rim + hub) / 2 + 0.75 * rim) * dpr;
        constexpr int steps = 7200;
        std::vector<double> profile(steps);
        for (int k = 0; k < steps; ++k) {
            const double a = k * 2 * M_PI / steps;
            profile[k] = sample(img, cx + r * std::sin(a), cy - r * std::cos(a));
        }
        std::vector<double> sorted = profile;
        std::nth_element(sorted.begin(), sorted.begin() + steps / 2, sorted.end());
        const double fill = sorted[steps / 2];
        double far = 0;
        for (double v : profile) {
            far = std::max(far, std::abs(v - fill));
        }
        QVERIFY2(far > 20, "no slice borders found");
        std::vector<double> borders; // centre angle of each run away from the fill
        bool in = false;
        int start = 0;
        for (int k = 0; k <= steps; ++k) {
            const bool off = std::abs(profile[k % steps] - fill) > 0.35 * far;
            if (off && !in) {
                start = k;
                in = true;
            } else if (!off && in) {
                borders.push_back(std::fmod((start + k - 1) / 2.0 * 360.0 / steps, 360.0));
                in = false;
            }
        }
        if (borders.size() == std::size_t(count) + 1 && !borders.empty()) {
            borders.erase(borders.begin()); // a run across 0 degrees, counted twice
        }
        QCOMPARE(int(borders.size()), count);
        std::sort(borders.begin(), borders.end());
        double worst = 0;
        for (int i = 0; i < count; ++i) {
            const double width = std::fmod(borders[(i + 1) % count] - borders[i] + 360.0, 360.0);
            worst = std::max(worst, std::abs(width - 360.0 / count));
        }
        // Within a pixel and a half at that radius (the sampling is 0.05 degrees).
        const double pixel = 180.0 / M_PI / r;
        QVERIFY2(worst <= 1.5 * pixel, qPrintable(QStringLiteral("slices differ by %1 degrees (a pixel is %2)").arg(worst).arg(pixel)));

        // A border is anti-aliased: across it, more than two levels between
        // fill and line.
        std::set<int> levels;
        const int k0 = int(borders[0] / 360.0 * steps);
        for (int k = k0 - 40; k <= k0 + 40; ++k) {
            levels.insert(int(std::round(profile[(k + steps) % steps])));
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

        // The hub's text ("Even") is anti-aliased, not a two-tone bitmap.
        std::set<int> textLevels;
        for (int y = int(cy - 8 * dpr); y < int(cy + 8 * dpr); ++y) {
            for (int x = int(cx - 20 * dpr); x < int(cx + 20 * dpr); ++x) {
                textLevels.insert(int(lum(img.pixel(x, y))) / 8);
            }
        }
        QVERIFY2(textLevels.size() > 4, qPrintable(QStringLiteral("%1 levels in the hub text").arg(textLevels.size())));
        QMetaObject::invokeMethod(pie, "dismiss");
    }

private:
    QQmlEngine m_engine;
};

QTEST_MAIN(FractionalScaleTest)
#include "fractionalscale_test.moc"
