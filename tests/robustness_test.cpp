// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Robustness: hostile or broken input never crashes the core or leaves it in
// an inconsistent state. Menu documents that are malformed, very deep or very
// wide; and long random sequences of intents with points that are off screen,
// huge, or not numbers at all (a pointer position of NaN from a device or a
// compositor bug), on screens of any size, at every zoom, in both modes.

#include "menuformat.h"
#include "statemachine.h"
#include "testmenus.h"

#include <QFile>
#include <QTest>

#include <cmath>
#include <limits>
#include <random>

using namespace ticktock::pieengine;

namespace
{
const double NaN = std::numeric_limits<double>::quiet_NaN();
const double Inf = std::numeric_limits<double>::infinity();

std::string nested(int depth)
{
    std::string json = R"({"format":"org.ticktock.menu","version":1,"menu":)";
    for (int i = 0; i < depth; ++i) {
        json += R"({"id":"n)" + std::to_string(i) + R"(","label":"N","items":[)";
    }
    json += R"({"id":"leaf","label":"Leaf","action":{"type":"t"}})";
    for (int i = 0; i < depth; ++i) {
        json += "]}";
    }
    return json + "}";
}

std::string wide(int count)
{
    std::string json = R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"w","label":"W","items":[)";
    for (int i = 0; i < count; ++i) {
        json += (i ? "," : "") + std::string(R"({"id":"i)") + std::to_string(i) + R"(","label":"I","action":{"type":"t"}})";
    }
    return json + "]}}";
}

/// Everything a host or a look reads must be consistent after any intent.
bool consistent(const PieStateMachine &pie, QString *why)
{
    auto fail = [why](const char *what) {
        *why = QString::fromLatin1(what);
        return false;
    };
    if (pie.zoom() < pie.metrics().minZoom || pie.zoom() > pie.metrics().maxZoom || !std::isfinite(pie.zoom())) {
        return fail("zoom outside the limits");
    }
    if (!pie.isOpen()) {
        // Levels may be kept for a close animation; nothing is aimed or held.
        if (pie.aimed() || pie.held() || pie.hubAimed() || pie.backAimed()) {
            return fail("a closed pie still aims or holds");
        }
        return true;
    }
    if (pie.levels().empty()) {
        return fail("open with no level");
    }
    const Level &newest = pie.levels().back();
    if (!newest.item) {
        return fail("a level with no item");
    }
    if (newest.geometry.slices.size() != newest.item->items.size()) {
        return fail("slices and items differ in number");
    }
    if (pie.aimed() && *pie.aimed() >= newest.item->items.size()) {
        return fail("aimed slice out of range");
    }
    for (const Level &l : pie.levels()) {
        const PieGeometry &g = l.geometry;
        if (!std::isfinite(g.center.x) || !std::isfinite(g.center.y) || !std::isfinite(g.radius) || !std::isfinite(g.hubRadius)) {
            return fail("geometry not finite");
        }
        if (g.form == PieForm::Arc && g.radius <= g.innerRadius) {
            return fail("a child-ring arc with no band (audit PE-03)");
        }
        if (g.form == PieForm::List && g.rowHeight <= 0) {
            return fail("a list with no row height (audit PE-15)");
        }
        for (const SliceGeometry &s : g.slices) {
            if (!std::isfinite(s.from) || !std::isfinite(s.to) || !std::isfinite(s.center)) {
                return fail("slice angle not finite");
            }
        }
    }
    (void)pie.hubLabel();
    (void)pie.hubDescription();
    (void)pie.aimedItem();
    return true;
}
} // namespace

class RobustnessTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void malformedDocumentsAreRefused_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::newRow("empty") << QByteArray("");
        QTest::newRow("null") << QByteArray("null");
        QTest::newRow("array") << QByteArray("[]");
        QTest::newRow("number") << QByteArray("42");
        QTest::newRow("not json") << QByteArray("{format:");
        QTest::newRow("no menu") << QByteArray(R"({"format":"org.ticktock.menu","version":1})");
        QTest::newRow("menu is a string") << QByteArray(R"({"format":"org.ticktock.menu","version":1,"menu":"x"})");
        QTest::newRow("version is a string") << QByteArray(R"({"format":"org.ticktock.menu","version":"1","menu":{"id":"a","label":"A"}})");
        QTest::newRow("version negative") << QByteArray(R"({"format":"org.ticktock.menu","version":-1,"menu":{"id":"a","label":"A"}})");
        QTest::newRow("version huge") << QByteArray(R"({"format":"org.ticktock.menu","version":1e300,"menu":{"id":"a","label":"A"}})");
        QTest::newRow("items is an object") << QByteArray(R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"a","label":"A","items":{}}})");
        QTest::newRow("item is a number") << QByteArray(R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"a","label":"A","items":[1]}})");
        QTest::newRow("label is an array") << QByteArray(R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"a","label":["A"]}})");
        QTest::newRow("args not strings") << QByteArray(R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"a","label":"A","items":[{"id":"x","label":"X","action":{"type":"t","args":{"k":[1]}}}]}})");
        QTest::newRow("control is a string") << QByteArray(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"a","label":"A","items":[{"id":"x","label":"X","control":"dial"}]}})");
        QTest::newRow("invalid utf-8") << QByteArray("{\"format\":\"org.ticktock.menu\",\"version\":1,\"menu\":{\"id\":\"\xff\xfe\",\"label\":\"\xc3\"}}");
        QTest::newRow("embedded nul") << QByteArray("{\"format\":\"org.ticktock.menu\",\"version\":1,\"menu\":{\"id\":\"a\0b\",\"label\":\"A\"}}", 70);
    }
    void malformedDocumentsAreRefused()
    {
        QFETCH(QByteArray, json);
        const MenuReadResult r = readMenu(json.toStdString());
        // Read or refused with a reason, never a crash; a menu read is valid.
        QVERIFY(r.menu || !r.errors.empty());
        if (r.menu) {
            QVERIFY(validate(*r.menu).empty());
        }
    }

    void truncatedDocuments()
    {
        QFile f(QStringLiteral(EXAMPLE_CONTROLS));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const std::string full = f.readAll().toStdString();
        QVERIFY(readMenu(full).menu);
        for (std::size_t n = 0; n < full.size(); n += 7) {
            const MenuReadResult r = readMenu(full.substr(0, n));
            QVERIFY(!r.menu);
            QVERIFY(!r.errors.empty());
        }
    }

    void veryDeepAndVeryWide()
    {
        for (int depth : {1, 10, 100, 500}) {
            const MenuReadResult r = readMenu(nested(depth));
            QVERIFY2(r.menu || !r.errors.empty(), qPrintable(QString::number(depth)));
            if (r.menu) {
                // Opening it all the way down by keys stays consistent.
                PieStateMachine pie;
                pie.summon(*r.menu, {500, 500}, {0, 0, 1000, 1000}, Mode::NodeChain, false);
                QString why;
                for (int i = 0; i < depth + 2 && pie.isOpen(); ++i) {
                    pie.step(1);
                    pie.select();
                    QVERIFY2(consistent(pie, &why), qPrintable(why));
                }
            }
        }
        const MenuReadResult r = readMenu(wide(5000));
        QVERIFY(r.menu);
        PieStateMachine pie;
        pie.summon(*r.menu, {500, 500}, {0, 0, 1000, 1000}, Mode::ChildRing, false);
        QString why;
        QVERIFY2(consistent(pie, &why), qPrintable(why));
        pie.pointerMoved({500, 900});
        pie.step(-1);
        QVERIFY2(consistent(pie, &why), qPrintable(why));
    }

    // A menu built in C++ skips the reader's validation: an empty pie, a
    // submenu with no items, and every slice dimmed.
    void degenerateMenusFromCpp()
    {
        Menu empty;
        empty.root.id = "e";
        Menu all = testmenus::flat(4);
        for (MenuItem &m : all.root.items) {
            m.enabled = false;
        }
        Menu hollowSub = testmenus::flat(3);
        hollowSub.root.items[1].action = {};
        hollowSub.root.items[1].items.clear();
        for (const Menu &menu : {empty, all, hollowSub}) {
            for (Mode mode : {Mode::NodeChain, Mode::ChildRing}) {
                PieStateMachine pie;
                pie.summon(menu, {300, 300}, {0, 0, 600, 600}, mode, false);
                QString why;
                QVERIFY2(consistent(pie, &why), qPrintable(why));
                for (Point p : {Point{300, 100}, Point{500, 300}, Point{300, 500}, Point{100, 300}}) {
                    pie.pointerMoved(p);
                    pie.pointerPressed(p);
                    pie.pointerReleased(p);
                    QVERIFY2(consistent(pie, &why), qPrintable(why));
                }
                pie.step(1);
                pie.select();
                pie.quickSelect("Ctrl+X");
                QVERIFY2(consistent(pie, &why), qPrintable(why));
            }
        }
    }

    // Points that are not numbers, infinite or far away never aim, choose or
    // move anything by themselves, and never corrupt the state.
    void pointsThatAreNotNumbers()
    {
        const Menu menu = testmenus::deep(8, 3);
        for (Mode mode : {Mode::NodeChain, Mode::ChildRing}) {
            PieStateMachine pie;
            int activated = 0;
            Callbacks cb;
            cb.activated = [&](const std::vector<std::string> &, const MenuItem &) {
                ++activated;
            };
            pie.setCallbacks(cb);
            pie.summon(menu, {960, 540}, {0, 0, 1920, 1080}, mode, false);
            QString why;
            for (Point p : {Point{NaN, 540}, Point{960, NaN}, Point{NaN, NaN}, Point{Inf, 0}, Point{-Inf, -Inf}}) {
                pie.pointerMoved(p);
                QVERIFY2(consistent(pie, &why), qPrintable(why));
                pie.pointerPressed(p);
                pie.pointerReleased(p);
                QVERIFY2(consistent(pie, &why), qPrintable(why));
            }
            QCOMPARE(activated, 0);
            QVERIFY(pie.isOpen());
            // Far away but real: aims by angle, as any point to the screen
            // edge, and opens nothing (movement alone never opens a submenu,
            // the pie navigation rule of 2026-12-01).
            const std::size_t levelsBefore = pie.levels().size();
            pie.pointerMoved({960, 1e12});
            QVERIFY(pie.aimed().has_value());
            QCOMPARE(pie.levels().size(), levelsBefore);
            QVERIFY2(consistent(pie, &why), qPrintable(why));
        }
    }

    // A summon at a point that is not a number, or on a screen of no size.
    void summonAnywhere()
    {
        const Menu menu = testmenus::deep(5, 2);
        const std::vector<Rect> screens = {{0, 0, 1920, 1080}, {0, 0, 0, 0}, {100, 100, 1, 1}, {0, 0, -50, -50}, {-1920, 0, 1920, 1080}, {0, 0, NaN, 100}};
        const std::vector<Point> points = {{0, 0}, {-500, -500}, {1e9, 1e9}, {NaN, 10}, {Inf, Inf}};
        for (const Rect &screen : screens) {
            for (const Point &at : points) {
                for (Mode mode : {Mode::NodeChain, Mode::ChildRing}) {
                    PieStateMachine pie;
                    pie.summon(menu, at, screen, mode, false, false, 2.0);
                    QString why;
                    QVERIFY2(consistent(pie, &why), qPrintable(why));
                    pie.step(1);
                    pie.select(); // opens a submenu
                    pie.zoomBy(5);
                    pie.setMode(mode == Mode::NodeChain ? Mode::ChildRing : Mode::NodeChain);
                    pie.back();
                    QVERIFY2(consistent(pie, &why), qPrintable(why));
                }
            }
        }
    }

    // Long random sequences of every intent, on several menus, seeded so a
    // failure can be replayed.
    void randomIntents()
    {
        QFile f(QStringLiteral(EXAMPLE_CONTROLS));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const MenuReadResult controls = readMenu(f.readAll().toStdString());
        QVERIFY(controls.menu);
        Menu mixed = testmenus::deep(3, 4);
        mixed.root.items[1].enabled = false;
        mixed.root.items[2].items[0].shortcut = "Ctrl+A";
        const std::vector<Menu> menus = {testmenus::deep(8, 3), testmenus::flat(1), testmenus::flat(12), testmenus::deep(2, 5), mixed, *controls.menu};

        for (unsigned seed = 1; seed <= 300; ++seed) {
            std::mt19937 rng(seed);
            auto pick = [&](int n) {
                return int(rng() % unsigned(n));
            };
            auto coord = [&](double span) {
                switch (pick(12)) {
                case 0:
                    return NaN;
                case 1:
                    return pick(2) ? 1e7 : -1e7;
                default:
                    return std::uniform_real_distribution<double>(-0.2 * span, 1.2 * span)(rng);
                }
            };
            const Menu &menu = menus[std::size_t(pick(int(menus.size())))];
            const Rect screen{0, 0, 1280, 800};
            PieStateMachine pie;
            int closedCount = 0;
            Callbacks cb;
            cb.closed = [&](CloseReason) {
                ++closedCount;
            };
            pie.setCallbacks(cb);
            pie.setControlsAvailable(pick(2));
            for (int op = 0; op < 200; ++op) {
                const Point p{coord(1280), coord(800)};
                switch (pick(16)) {
                case 0:
                    pie.summon(menu, p, screen, pick(2) ? Mode::NodeChain : Mode::ChildRing, pick(2), pick(2), 0.4 + pick(30) / 10.0);
                    break;
                case 1:
                case 2:
                case 3:
                    pie.pointerMoved(p);
                    break;
                case 4:
                    pie.pointerPressed(p);
                    break;
                case 5:
                    pie.pointerReleased(p);
                    break;
                case 6:
                    pie.step(pick(2) ? 1 : -1);
                    break;
                case 7:
                    pie.select();
                    break;
                case 8:
                    pie.back();
                    break;
                case 9:
                    pie.home();
                    break;
                case 10:
                    pie.zoomBy(pick(9) - 4);
                    break;
                case 11:
                    pie.setMode(pick(2) ? Mode::NodeChain : Mode::ChildRing);
                    break;
                case 12:
                    pie.chooseItem(std::size_t(pick(14)));
                    break;
                case 13:
                    pie.quickSelect(pick(2) ? "Ctrl+A" : "");
                    break;
                case 14:
                    pie.done();
                    break;
                case 15:
                    if (pick(8) == 0) {
                        pie.dismiss();
                    } else {
                        pie.setZoom(pick(4) ? 0.3 + pick(40) / 10.0 : NaN);
                    }
                    break;
                }
                QString why;
                QVERIFY2(consistent(pie, &why), qPrintable(QStringLiteral("seed %1, op %2: %3").arg(seed).arg(op).arg(why)));
            }
        }
    }
};

QTEST_GUILESS_MAIN(RobustnessTest)
#include "robustness_test.moc"
