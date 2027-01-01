// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Done-when checks 2 and 3 (README): a stroke gives the same result as a node
// chain and as child rings at every zoom; and the state machine's tables for
// Back, hub-to-home and dismissing pass.

#include "statemachine.h"
#include "testmenus.h"

#include <QTest>
#include <limits>
#include <QElapsedTimer>

#include <cmath>
#include <cstdint>

using namespace ticktock::pieengine;

namespace
{
const Rect screen{0, 0, 1920, 1080};

struct Recorder {
    std::vector<std::vector<std::string>> activated;
    std::vector<CloseReason> closed;
    int homeRequests = 0;

    Callbacks callbacks()
    {
        Callbacks cb;
        cb.activated = [this](const std::vector<std::string> &path, const MenuItem &) {
            activated.push_back(path);
        };
        cb.closed = [this](CloseReason r) {
            closed.push_back(r);
        };
        cb.homeRequested = [this] {
            ++homeRequests;
        };
        return cb;
    }
};

std::string joined(const std::vector<std::string> &path)
{
    std::string s;
    for (const std::string &p : path) {
        s += (s.empty() ? "" : "/") + p;
    }
    return s;
}

// The node chain path through `directions` (one per level), by the two
// activations of the pie navigation rule (2026-12-01): a press at the hub, a
// move onto the first slice and its release (the held activate), then a click
// on each slice after it. Movement alone opens nothing.
std::string strokeNodeChain(PieStateMachine &pie, const std::vector<int> &directions)
{
    Recorder rec;
    pie.setCallbacks(rec.callbacks());
    for (std::size_t leg = 0; leg < directions.size(); ++leg) {
        const PieGeometry &g = pie.levels().back().geometry;
        const Point on = pointAt(g.center, g.slices[std::size_t(directions[leg])].center, g.radius - 10);
        if (leg == 0) {
            pie.pointerPressed(g.center);
            // Far past the rim and the commit distance first: nothing opens.
            pie.pointerMoved(pointAt(g.center, g.slices[std::size_t(directions[leg])].center, g.radius + 3 * pie.metrics().commitDistancePx()));
            if (pie.levels().size() != 1) {
                return "moved into a submenu";
            }
            pie.pointerMoved(on);
        } else {
            pie.pointerMoved(on);
            pie.pointerPressed(on);
        }
        pie.pointerReleased(on);
    }
    return rec.activated.empty() ? std::string() : joined(rec.activated.front());
}

// The same directions as child rings, aimed by angle (as a stick or a pointer
// at the ring) and confirmed each time.
std::string aimChildRings(PieStateMachine &pie, const std::vector<int> &directions)
{
    Recorder rec;
    pie.setCallbacks(rec.callbacks());
    for (int d : directions) {
        const PieGeometry &g = pie.levels().back().geometry;
        // A level with no room for its ring on the screen is a list: its row.
        const double row = g.rowTops.empty() ? g.rowHeight * d : g.rowTops[std::size_t(d)];
        pie.pointerMoved(g.form == PieForm::List ? Point{g.center.x + 10, g.center.y + row + g.rowHeight / 2}
                                                 : pointAt(g.center, g.slices[std::size_t(d)].center, g.radius - 2));
        pie.select();
    }
    return rec.activated.empty() ? std::string() : joined(rec.activated.front());
}

// The same path with the keyboard: steps clockwise from nothing aimed.
std::string stepChildRings(PieStateMachine &pie, const std::vector<int> &directions)
{
    Recorder rec;
    pie.setCallbacks(rec.callbacks());
    for (int d : directions) {
        pie.step(d + 1);
        pie.select();
    }
    return rec.activated.empty() ? std::string() : joined(rec.activated.front());
}
} // namespace

class StateMachineTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // Design question 28 (the maintainer, 2026-12-10): "Quarter fan wins,
    // narrower is ok, that's what the icon bubble is designed to
    // workaround." Eight slices summoned at a corner open as XC-1's flush
    // quarter fan, every slice kept at 11.25 degrees, below minSliceArc;
    // never a half fan, never fewer slices. Each slice is still aimed in
    // its own direction.
    void cornerFanKeepsEverySlice()
    {
        QCOMPARE(Metrics{}.minSliceArc, 30.0);
        const std::vector<std::pair<Point, Point>> corners{{{5, 5}, {0, 0}}, {{1915, 5}, {1920, 0}}, {{1915, 1075}, {1920, 1080}}, {{5, 1075}, {0, 1080}}};
        for (const auto &[at, corner] : corners) {
            const QString where = QStringLiteral("at %1,%2").arg(at.x).arg(at.y);
            PieStateMachine pie;
            pie.summon(testmenus::flat(8), at, screen, Mode::NodeChain, false, false);
            QVERIFY2(pie.isOpen(), qPrintable(where));
            const PieGeometry &g = pie.levels().back().geometry;
            QVERIFY2(g.form == PieForm::CornerFan, qPrintable(where + QStringLiteral(": form %1").arg(int(g.form))));
            QCOMPARE(g.center.x, corner.x);
            QCOMPARE(g.center.y, corner.y);
            QCOMPARE(g.span, 90.0);
            QCOMPARE(g.slices.size(), std::size_t(8));
            for (std::size_t k = 0; k < g.slices.size(); ++k) {
                const SliceGeometry &s = g.slices[k];
                QVERIFY2(std::fabs((s.to - s.from) - 11.25) < 1e-9, qPrintable(where));
                pie.pointerMoved(pointAt(g.center, s.center, g.radius - 5));
                QVERIFY2(pie.aimed().value_or(99) == s.index, qPrintable(where + QStringLiteral(": slice %1").arg(k)));
            }
        }
    }

    // The maintainer, 2026-12-25: a pie moved to fit on screen aims nothing
    // until the pointer moves. Summoned 100 px from the bottom-left corner,
    // the file pie is a quarter fan with its apex in the corner, 141 px from
    // the resting pointer: on a slice. A report at the summon point (the new
    // surface's enter) aims nothing; the first motion aims as always.
    void shiftedPieWaitsForMotion()
    {
        const Point at{100, 980};
        // A finger rests nowhere: it aims at once, as before. This also shows
        // the summon point lies on a slice.
        PieStateMachine touch;
        touch.setPointerRests(false);
        touch.summon(testmenus::flat(8), at, screen, Mode::NodeChain, false, false);
        QCOMPARE(int(touch.levels().back().geometry.form), int(PieForm::CornerFan));
        QVERIFY(!touch.aimWaitsForMotion());
        touch.pointerMoved(at);
        QVERIFY(touch.aimed().has_value());
        const std::size_t under = *touch.aimed();

        PieStateMachine pie;
        pie.summon(testmenus::flat(8), at, screen, Mode::NodeChain, false, false);
        const PieGeometry &g = pie.levels().back().geometry;
        QCOMPARE(g.center.x, 0.0);
        QCOMPARE(g.center.y, 1080.0);
        QVERIFY(pie.aimWaitsForMotion());
        pie.pointerMoved(at);
        QVERIFY(!pie.aimed());
        QCOMPARE(pie.hubLabel(), pie.levels().back().item->label);
        // Rounding (a whole-pixel summon point, a fractional pointer) is no motion.
        pie.pointerMoved({at.x + 0.75, at.y - 0.75});
        QVERIFY(!pie.aimed());
        QVERIFY(pie.aimWaitsForMotion());
        // The keys aim at once, and a still pointer does not take it from them.
        pie.step(1);
        QVERIFY(pie.aimed().has_value());
        const std::size_t stepped = *pie.aimed();
        pie.pointerMoved(at);
        QCOMPARE(pie.aimed().value_or(99), stepped);
        // The first motion aims what is under the pointer, as always.
        pie.pointerMoved({at.x + 3, at.y});
        QVERIFY(!pie.aimWaitsForMotion());
        QVERIFY(pie.aimed().has_value());
        pie.pointerMoved(at);
        QCOMPARE(pie.aimed().value_or(99), under);
        // The next summon waits again.
        pie.summon(testmenus::flat(8), at, screen, Mode::NodeChain, false, false);
        QVERIFY(pie.aimWaitsForMotion());
        pie.pointerMoved(at);
        QVERIFY(!pie.aimed());
    }

    // Not moved, not waiting: a pie centred on the pointer, a fan the host
    // places (the Timepiece's) and a list beside the pointer aim at the first
    // report, as before. A hub kept clear of an edge is a move.
    void unshiftedPieAimsAtOnce()
    {
        PieStateMachine pie;
        const Point mid{960, 540};
        pie.summon(testmenus::flat(8), mid, screen, Mode::NodeChain, false, false);
        QVERIFY(!pie.aimWaitsForMotion());
        const PieGeometry &g = pie.levels().back().geometry;
        const Point on = pointAt(g.center, g.slices[2].center, g.radius - 10);
        pie.pointerMoved(on);
        QCOMPARE(pie.aimed().value_or(99), std::size_t(2));

        Anchor fan;
        fan.form = PieForm::EdgeFan;
        fan.spanStart = 270;
        pie.summon(testmenus::flat(5), {960, 1080}, screen, Mode::NodeChain, false, false, 1.0, fan);
        QVERIFY(!pie.aimWaitsForMotion());

        // The List form opens beside the pointer by design: not a shift.
        pie.summon(testmenus::flat(5), {1900, 1060}, screen, Mode::NodeChain, false, false, 1.0, std::nullopt, SummonForm::List);
        QVERIFY(!pie.aimWaitsForMotion());

        // A hub kept clear of the left edge is a shift too.
        pie.summon(testmenus::flat(8), {20, 540}, screen, Mode::NodeChain, false, false);
        QVERIFY(pie.levels().back().geometry.center.x > 20 + PieStateMachine::restSlop());
        QVERIFY(pie.aimWaitsForMotion());
    }

    // The same for a hollow ring (rule 2.32) moved off its content: Plasma's
    // desktop asks for the file pie around an icon at the top of the screen,
    // the ring is pushed down to fit, and the pointer resting on the icon
    // lies on a slice. The engine does not know where on the icon: the
    // pointer's first report on it says, and aims nothing.
    void shiftedRingWaitsForMotion()
    {
        Anchor ring;
        ring.form = PieForm::Full;
        ring.hollow = true;
        ring.target = {116, 0, 116, 98};
        const Point centre{174, 49};
        const Point resting{170, 45}; // on the icon, not its middle
        PieStateMachine touch;
        touch.setPointerRests(false);
        touch.summon(testmenus::flat(8), centre, screen, Mode::NodeChain, false, false, 1.0, ring);
        QVERIFY(touch.levels().back().geometry.center.y > centre.y + 50);
        QVERIFY(!touch.aimWaitsForMotion());
        touch.pointerMoved(resting);
        QVERIFY(touch.aimed().has_value());

        PieStateMachine pie;
        pie.summon(testmenus::flat(8), centre, screen, Mode::NodeChain, false, false, 1.0, ring);
        QVERIFY(pie.aimWaitsForMotion());
        pie.pointerMoved(resting);
        QVERIFY(!pie.aimed());
        pie.pointerMoved({resting.x + 1, resting.y});
        QVERIFY(!pie.aimed());
        pie.pointerMoved({resting.x + 4, resting.y});
        QVERIFY(!pie.aimWaitsForMotion());
        QVERIFY(pie.aimed().has_value());

        // A first report off the content is motion already: it aims.
        pie.summon(testmenus::flat(8), centre, screen, Mode::NodeChain, false, false, 1.0, ring);
        const PieGeometry &g = pie.levels().back().geometry;
        pie.pointerMoved(pointAt(g.center, g.slices[4].center, g.radius - 5));
        QCOMPARE(pie.aimed().value_or(99), std::size_t(4));

        // Around its content in the middle of the screen, nothing moved: the
        // pointer is in the opening, and nothing waits.
        ring.target = {900, 500, 96, 96};
        pie.summon(testmenus::flat(8), {948, 548}, screen, Mode::NodeChain, false, false, 1.0, ring);
        QVERIFY(!pie.aimWaitsForMotion());

        // A held summon let go on the content chooses nothing.
        Recorder rec;
        PieStateMachine held(Metrics{}, rec.callbacks());
        ring.target = {116, 0, 116, 98};
        held.summon(testmenus::flat(8), centre, screen, Mode::NodeChain, false, true, 1.0, ring);
        held.pointerReleased(resting);
        QVERIFY(held.isOpen());
        QVERIFY(rec.activated.empty());
    }

    // A held summon (a right-button press) let go where it began, the pie
    // moved away: nothing was aimed, so nothing is chosen and the pie stays
    // open. A press is input wherever it is: a click there aims and chooses.
    void shiftedHeldSummonReleasedInPlace()
    {
        const Point at{100, 980};
        Recorder rec;
        PieStateMachine pie(Metrics{}, rec.callbacks());
        pie.summon(testmenus::flat(8), at, screen, Mode::NodeChain, false, true);
        QVERIFY(pie.held());
        pie.pointerMoved(at);
        pie.pointerReleased(at);
        QVERIFY(pie.isOpen());
        QVERIFY(!pie.held());
        QVERIFY(rec.activated.empty());
        QVERIFY(!pie.aimed());
        pie.pointerPressed(at);
        QVERIFY(!pie.aimWaitsForMotion());
        QVERIFY(pie.aimed().has_value());
        pie.pointerReleased(at);
        QCOMPARE(rec.activated.size(), std::size_t(1));

        // Moved, then let go: the stroke chooses as always.
        Recorder stroke;
        PieStateMachine held(Metrics{}, stroke.callbacks());
        held.summon(testmenus::flat(8), at, screen, Mode::NodeChain, false, true);
        held.pointerMoved({at.x + 4, at.y + 4});
        held.pointerReleased({at.x + 4, at.y + 4});
        QCOMPARE(stroke.activated.size(), std::size_t(1));

        // A touch hold let go in place chooses, as before.
        Recorder finger;
        PieStateMachine touch(Metrics{}, finger.callbacks());
        touch.setPointerRests(false);
        touch.summon(testmenus::flat(8), at, screen, Mode::NodeChain, false, true);
        touch.pointerReleased(at);
        QCOMPARE(finger.activated.size(), std::size_t(1));
    }

    // A layout per form (tick-tock-themes' Fan and Half-fan tabs): opened as
    // an edge fan, the level shows its `layouts.fan` order along the sweep
    // from the counter-clockwise end; a corner fan its `layouts.corner`, else
    // the fan's; a full pie its items as given. "empty" keeps a slot nobody
    // can aim.
    void formLayouts_data()
    {
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        QTest::addColumn<int>("form");
        QTest::addColumn<double>("start"); // the counter-clockwise end
        // The corner's own list: none, one that places items, or one that
        // names none, which counts as absent (audit PE-10).
        QTest::addColumn<QString>("cornerList");
        QTest::newRow("bottom edge: 9 to 3 o'clock") << 960.0 << 1075.0 << int(PieForm::EdgeFan) << 270.0 << QString();
        QTest::newRow("left edge: 12 to 6 o'clock") << 5.0 << 540.0 << int(PieForm::EdgeFan) << 0.0 << QString();
        QTest::newRow("bottom-left corner, own list") << 5.0 << 1075.0 << int(PieForm::CornerFan) << 0.0 << QStringLiteral("own");
        QTest::newRow("bottom-left corner, the fan's list") << 5.0 << 1075.0 << int(PieForm::CornerFan) << 0.0 << QString();
        QTest::newRow("bottom-left corner, own list naming nothing") << 5.0 << 1075.0 << int(PieForm::CornerFan) << 0.0 << QStringLiteral("empty");
    }

    void formLayouts()
    {
        QFETCH(double, x);
        QFETCH(double, y);
        QFETCH(int, form);
        QFETCH(double, start);
        QFETCH(QString, cornerList);
        Menu menu = testmenus::flat(4); // ids "0" to "3"
        menu.root.layouts.fan = std::vector<std::string>{"item:2", "empty", "item:0", "item:nothing", "item:1", "item:2"};
        if (cornerList == QLatin1String("own")) {
            menu.root.layouts.corner = std::vector<std::string>{"item:3", "item:1"};
        } else if (cornerList == QLatin1String("empty")) {
            menu.root.layouts.corner = std::vector<std::string>{"empty", "item:nothing"};
        }
        const bool own = cornerList == QLatin1String("own");
        const std::vector<int> expected = own ? std::vector<int>{3, 1} : std::vector<int>{2, -1, 0, -1, 1, -1};
        PieStateMachine pie;
        pie.summon(menu, {x, y}, screen, Mode::NodeChain, false, false);
        const PieGeometry &g = pie.levels().back().geometry;
        QCOMPARE(int(g.form), form);
        QCOMPARE(g.spanStart, start);
        const double width = g.span / double(expected.size());
        std::vector<std::size_t> stepped;
        for (std::size_t k = 0; k < expected.size(); ++k) {
            // Slot k along the sweep from the counter-clockwise end.
            pie.pointerMoved(pointAt(g.center, start + width * (double(k) + 0.5), g.radius - 5));
            if (expected[k] < 0) {
                QVERIFY2(!pie.aimed(), qPrintable(QStringLiteral("slot %1 should be empty").arg(k)));
            } else {
                QCOMPARE(pie.aimed().value_or(99), std::size_t(expected[k]));
                stepped.push_back(std::size_t(expected[k]));
            }
        }
        // Keys step along the same order, past the empty slots.
        PieStateMachine keys;
        keys.summon(menu, {x, y}, screen, Mode::NodeChain, false, false);
        for (std::size_t want : stepped) {
            keys.step(1);
            QCOMPARE(keys.aimed().value_or(99), want);
        }
        // Item "3" is on no fan list: not on the edge fan, and its shortcut
        // does nothing there.
        if (!own) {
            QVERIFY(!sliceFor(g, 3));
        }
        // In the middle of the screen: a full pie, its items as given.
        PieStateMachine full;
        full.summon(menu, {960, 540}, screen, Mode::NodeChain, false, false);
        QCOMPARE(int(full.levels().back().geometry.form), int(PieForm::Full));
        for (std::size_t k = 0; k < 4; ++k) {
            QCOMPARE(full.levels().back().geometry.slices[k].index, k);
        }
    }

    // A child ring opened from a slice of an arranged fan centres on that slice.
    void formLayoutChildRing()
    {
        Menu menu = testmenus::deep(3, 2);
        menu.root.layouts.fan = std::vector<std::string>{"item:2", "item:0", "item:1"};
        PieStateMachine pie;
        pie.summon(menu, {960, 1075}, screen, Mode::ChildRing, false, false);
        const PieGeometry base = pie.levels().back().geometry;
        pie.step(2); // the middle slot: item 0, straight up (as given it would be on the left)
        QCOMPARE(pie.aimed().value_or(99), 0u);
        QVERIFY(std::fabs(std::remainder(sliceFor(base, 0)->center, 360.0)) < 1e-9);
        pie.select();
        QCOMPARE(pie.levels().size(), 2u);
        const PieGeometry &ring = pie.levels().back().geometry;
        QVERIFY(std::fabs(std::remainder(ring.spanStart + ring.span / 2 - sliceFor(base, 0)->center, 360.0)) < 1e-9);
    }

    void sameStrokeEveryModeEveryZoom_data()
    {
        QTest::addColumn<double>("zoom");
        QTest::addColumn<QList<int>>("path");
        for (double z : {0.5, 1.0, 1.6, 2.5}) {
            QTest::addRow("zoom %.1f, 2-5-1", z) << z << QList<int>{2, 5, 1};
            QTest::addRow("zoom %.1f, 0-7-3", z) << z << QList<int>{0, 7, 3};
            QTest::addRow("zoom %.1f, 6-6", z) << z << QList<int>{6, 6};
        }
    }

    void sameStrokeEveryModeEveryZoom()
    {
        QFETCH(double, zoom);
        QFETCH(QList<int>, path);
        const Menu menu = testmenus::deep(8, int(path.size()));
        const std::vector<int> dirs(path.begin(), path.end());
        std::string expected;
        for (int d : dirs) {
            expected += (expected.empty() ? "" : ".") + std::to_string(d);
        }
        // Ids are built as "<parent id>.<n>", so the path's last id spells it.

        PieStateMachine chain;
        chain.summon(menu, {700, 500}, screen, Mode::NodeChain, true, false, zoom);
        const std::string a = strokeNodeChain(chain, dirs);

        PieStateMachine rings;
        rings.summon(menu, {960, 540}, screen, Mode::ChildRing, true, false, zoom);
        const std::string b = aimChildRings(rings, dirs);

        PieStateMachine keys;
        keys.summon(menu, {960, 540}, screen, Mode::ChildRing, true, false, zoom);
        const std::string c = stepChildRings(keys, dirs);

        QVERIFY2(!a.empty(), "node chain chose nothing");
        QCOMPARE(a.substr(a.rfind('/') + 1), expected);
        QCOMPARE(b, a);
        QCOMPARE(c, a);
    }

    void modeSwitchKeepsThePath()
    {
        const Menu menu = testmenus::deep(8, 3);
        PieStateMachine pie;
        pie.summon(menu, {960, 540}, screen, Mode::ChildRing, true);
        pie.step(3); // slice 2
        pie.select();
        QCOMPARE(pie.levels().size(), 2u);
        pie.setMode(Mode::NodeChain); // the mouse moved
        // Audit LW-30: nothing moves under the gliding pointer yet...
        QCOMPARE(pie.mode(), Mode::ChildRing);
        QCOMPARE(pie.levels()[1].geometry.form, PieForm::Arc);
        // ...until the person changes the layout: here a zoom notch, which
        // re-lays out the same path as a node chain.
        pie.zoomBy(1);
        pie.zoomBy(-1);
        QCOMPARE(pie.mode(), Mode::NodeChain);
        QCOMPARE(pie.levels().size(), 2u);
        QCOMPARE(pie.levels()[1].item->id, std::string("2"));
        const PieGeometry &root = pie.levels()[0].geometry;
        const PieGeometry &child = pie.levels()[1].geometry;
        QVERIFY(distance(root.center, child.center) > root.radius);
        QCOMPARE(angleOf(root.center, child.center), 90.0);
    }

    // LW-30 (live walk, 2026-12-06): a ring opened from the keyboard, then a
    // glide of the mouse to a slice where the ring shows it and a click: the
    // click chooses that slice. The node chain the mouse asks for applies
    // from the submenu the click opens, at the click.
    void modeSwitchWaitsForTheNextLevel()
    {
        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        const Point c{960, 540};
        pie.summon(testmenus::deep(8, 3), c, screen, Mode::ChildRing, true);
        pie.step(1); // slice 0, by key
        pie.select();
        QCOMPARE(pie.levels().size(), 2u);
        const PieGeometry ring = pie.levels().back().geometry;
        QCOMPARE(ring.form, PieForm::Arc);
        const SliceGeometry target = ring.slices[2];
        const Point there = pointAt(ring.center, target.center, (ring.innerRadius + ring.radius) / 2);
        // The glide: the input layer switches to the node chain at its start.
        pie.pointerMoved({c.x + 3, c.y - 3});
        pie.setMode(Mode::NodeChain);
        for (int k = 1; k <= 10; ++k) {
            pie.pointerMoved({c.x + (there.x - c.x) * k / 10, c.y + (there.y - c.y) * k / 10});
        }
        QCOMPARE(pie.aimed().value_or(99), target.index);
        pie.pointerPressed(there);
        pie.pointerReleased(there);
        // That slice's submenu opened, as a node chain, at the click.
        QCOMPARE(pie.levels().size(), 3u);
        QCOMPARE(pie.levels()[2].chosenFromParent, target.index);
        QCOMPARE(pie.mode(), Mode::NodeChain);
        QVERIFY(distance(pie.levels()[2].geometry.center, pie.levels()[1].geometry.center) > 0);
        // A mode asked for and then taken back changes nothing.
        pie.setMode(Mode::ChildRing);
        pie.setMode(Mode::NodeChain);
        pie.back();
        QCOMPARE(pie.mode(), Mode::NodeChain);
    }

    // Back: Esc and right-click go back one level, then close (rule 1.12).
    void backTable_data()
    {
        QTest::addColumn<int>("depthBefore");
        QTest::addColumn<int>("depthAfter");
        QTest::addColumn<bool>("open");
        QTest::addColumn<int>("closeReason");
        QTest::newRow("top level closes") << 1 << 0 << false << int(CloseReason::Cancelled);
        QTest::newRow("level 2 returns to 1") << 2 << 1 << true << -1;
        QTest::newRow("level 3 returns to 2") << 3 << 2 << true << -1;
    }

    void backTable()
    {
        QFETCH(int, depthBefore);
        QFETCH(int, depthAfter);
        QFETCH(bool, open);
        QFETCH(int, closeReason);
        for (Mode mode : {Mode::NodeChain, Mode::ChildRing}) {
            Recorder rec;
            PieStateMachine pie({}, rec.callbacks());
            pie.summon(testmenus::deep(8, 3), {960, 540}, screen, mode, true);
            for (int i = 1; i < depthBefore; ++i) {
                pie.step(2);
                pie.select();
            }
            QCOMPARE(int(pie.levels().size()), depthBefore);
            pie.back();
            QCOMPARE(pie.isOpen(), open);
            if (open) {
                QCOMPARE(int(pie.levels().size()), depthAfter);
                QVERIFY(pie.aimed().has_value()); // pointing at where it came from
                QCOMPARE(*pie.aimed(), 1u);
            } else {
                QCOMPARE(rec.closed.size(), 1u);
                QCOMPARE(int(rec.closed.front()), closeReason);
            }
        }
    }

    // Hub to home (rules 1.4, 1.5): a deliberate click on the hub.
    void hubToHomeTable_data()
    {
        QTest::addColumn<bool>("isHome");
        QTest::addColumn<int>("depth");
        QTest::addColumn<int>("homeRequests");
        QTest::addColumn<int>("depthAfter");
        QTest::newRow("context pie asks for home") << false << 1 << 1 << 1;
        QTest::newRow("context submenu asks for home") << false << 2 << 1 << 2;
        QTest::newRow("home pie top level: nothing") << true << 1 << 0 << 1;
        QTest::newRow("home submenu returns to the top") << true << 2 << 0 << 1;
    }

    void hubToHomeTable()
    {
        QFETCH(bool, isHome);
        QFETCH(int, depth);
        QFETCH(int, homeRequests);
        QFETCH(int, depthAfter);
        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        pie.summon(testmenus::deep(8, 3), {960, 540}, screen, Mode::NodeChain, isHome);
        if (depth == 2) {
            pie.step(1);
            pie.select();
        }
        const Point hub = pie.levels().back().geometry.center;
        pie.pointerPressed(hub);
        pie.pointerReleased(hub);
        QCOMPARE(rec.homeRequests, homeRequests);
        QCOMPARE(int(pie.levels().size()), depthAfter);
        QVERIFY(pie.isOpen());
    }

    // Dismissing (rules 1.4, 1.12; motion studies "cancel" and "hubrelease").
    void dismissTable_data()
    {
        QTest::addColumn<QString>("script");
        QTest::addColumn<bool>("open");
        QTest::addColumn<int>("reason");
        QTest::addColumn<QString>("chosen");
        // Scripts: S = summoned by a held press (context), K = by a key;
        // o = move out onto slice 2, h = move back to the hub, p/r = press or
        // release where the pointer is, f = move far out past the screen edge
        // in slice 2's direction, x = Esc, d = host dismisses, w = host swaps
        // another pie in.
        QTest::newRow("held summon, out and back, release: cancel") << "Sohr" << false << int(CloseReason::Cancelled) << "";
        QTest::newRow("held summon released in the hub: stays open") << "Sr" << true << -1 << "";
        QTest::newRow("held summon, out, release: chooses") << "Sor" << false << int(CloseReason::Chosen) << "2";
        QTest::newRow("key summon, click a slice") << "Kopr" << false << int(CloseReason::Chosen) << "2";
        QTest::newRow("key summon, click far outside the pie still chooses") << "Kfpr" << false << int(CloseReason::Chosen) << "2";
        QTest::newRow("key summon, press on slice, drag to hub, release: cancel") << "Kophr" << false << int(CloseReason::Cancelled) << "";
        QTest::newRow("key summon, hover only: stays open") << "Koh" << true << -1 << "";
        QTest::newRow("Esc at the top level") << "Kx" << false << int(CloseReason::Cancelled) << "";
        QTest::newRow("host dismisses") << "Kd" << false << int(CloseReason::Dismissed) << "";
        // Audit F-04: another pie takes its place in the same spot.
        QTest::newRow("host swaps it out") << "Kow" << false << int(CloseReason::Swap) << "";
        QTest::newRow("swapped out mid-stroke") << "Sow" << false << int(CloseReason::Swap) << "";
    }

    void dismissTable()
    {
        QFETCH(QString, script);
        QFETCH(bool, open);
        QFETCH(int, reason);
        QFETCH(QString, chosen);
        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        const Point c{960, 540};
        const Menu menu = testmenus::flat(8);
        Point p = c;
        for (QChar ch : script) {
            const PieGeometry &g = pie.levels().empty() ? PieGeometry{} : pie.levels().back().geometry;
            switch (ch.toLatin1()) {
            case 'S':
                pie.summon(menu, c, screen, Mode::NodeChain, false, true);
                break;
            case 'K':
                pie.summon(menu, c, screen, Mode::NodeChain, false, false);
                break;
            case 'o':
                p = pointAt(c, g.slices[2].center, g.radius - 10);
                pie.pointerMoved(p);
                break;
            case 'f':
                p = pointAt(c, g.slices[2].center, 900);
                pie.pointerMoved(p);
                break;
            case 'h':
                p = c;
                pie.pointerMoved(p);
                break;
            case 'p':
                pie.pointerPressed(p);
                break;
            case 'r':
                pie.pointerReleased(p);
                break;
            case 'x':
                pie.back();
                break;
            case 'd':
                pie.dismiss();
                break;
            case 'w':
                pie.swapOut();
                break;
            }
        }
        QCOMPARE(pie.isOpen(), open);
        if (!open) {
            QCOMPARE(rec.closed.size(), 1u);
            QCOMPARE(int(rec.closed.front()), reason);
        }
        if (!chosen.isEmpty()) {
            QCOMPARE(rec.activated.size(), 1u);
            QCOMPARE(QString::fromStdString(joined(rec.activated.front())), chosen);
        } else {
            QVERIFY(rec.activated.empty());
        }
    }

    // The pie navigation rule (2026-12-01, overriding decision 9 and rule
    // 1.9's crossing): hovering, or a held stroke, past the rim and the commit
    // distance only aims; a click (or the release of a held activate) opens
    // the submenu, as a new pie where it happened.
    void movementOnlyAimsInANodeChain()
    {
        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        const Point c{960, 540};
        pie.summon(testmenus::deep(8, 2), c, screen, Mode::NodeChain, false, false); // a key summon
        const PieGeometry g = pie.levels().front().geometry;
        const double a = g.slices[2].center;
        const Point past = pointAt(c, a, g.radius + 3 * pie.metrics().commitDistancePx());
        pie.pointerMoved(pointAt(c, a, g.radius - 10));
        pie.pointerMoved(past);
        QCOMPARE(pie.levels().size(), 1u); // aimed only
        QCOMPARE(pie.aimed().value_or(99), 2u);
        // The click opens it, where the click is.
        pie.pointerPressed(past);
        pie.pointerReleased(past);
        QCOMPARE(pie.levels().size(), 2u);
        QCOMPARE(pie.levels().back().chosenFromParent, 2u);
        QCOMPARE(pie.levels().back().geometry.center.x, past.x);
        QCOMPARE(pie.levels().back().geometry.center.y, past.y);
        // Its slices take a click too; moving over them runs nothing.
        const PieGeometry &sub = pie.levels().back().geometry;
        const Point leaf = pointAt(sub.center, sub.slices[0].center, sub.radius - 10);
        pie.pointerMoved(pointAt(sub.center, sub.slices[0].center, 2000));
        pie.pointerMoved(leaf);
        QVERIFY(rec.activated.empty());
        pie.pointerPressed(leaf);
        pie.pointerReleased(leaf);
        QCOMPARE(rec.activated.size(), 1u);
        QCOMPARE(joined(rec.activated.front()), std::string("2/2.0"));

        // Held: the release opens it.
        PieStateMachine held;
        held.summon(testmenus::deep(8, 2), c, screen, Mode::NodeChain, false, true);
        held.pointerMoved(past);
        QCOMPARE(held.levels().size(), 1u);
        held.pointerReleased(past);
        QCOMPARE(held.levels().size(), 2u);

        // A release with no press before it chooses nothing.
        PieStateMachine stray;
        Recorder strayRec;
        stray.setCallbacks(strayRec.callbacks());
        stray.summon(testmenus::flat(8), c, screen, Mode::NodeChain, false, false);
        stray.pointerReleased(pointAt(c, 0, 100));
        QVERIFY(strayRec.activated.empty());
        QVERIFY(stray.isOpen());
    }

    // A summon by a held press (the maintainer, 2026-12-01): the summoning
    // button is the held activate. (a) Released over a slice, it chooses.
    // (b) Released over the hub without ever aiming at a slice, the pie stays
    // open and switches to activate-to-select: only a click or Enter chooses.
    // (c) Aimed at a slice, dragged back to the hub and released, it cancels:
    // the pie closes, choosing nothing (rules 1.4 and 1.12; kept by the
    // maintainer, 2026-12-01).
    void heldSummonReleaseCases()
    {
        const Point c{960, 540};
        {
            Recorder rec;
            PieStateMachine pie({}, rec.callbacks());
            pie.summon(testmenus::flat(8), c, screen, Mode::NodeChain, false, true);
            const PieGeometry g = pie.levels().front().geometry;
            const Point on = pointAt(c, g.slices[3].center, g.radius + 300); // far out still counts (rule 1.12)
            pie.pointerMoved(on);
            QVERIFY(rec.activated.empty());
            pie.pointerReleased(on);
            QCOMPARE(rec.activated.size(), 1u);
            QCOMPARE(joined(rec.activated.front()), std::string("3"));
        }
        {
            Recorder rec;
            PieStateMachine pie({}, rec.callbacks());
            pie.summon(testmenus::flat(8), c, screen, Mode::NodeChain, false, true);
            pie.pointerMoved({c.x + 5, c.y - 5}); // within the hub
            pie.pointerReleased({c.x + 5, c.y - 5});
            QVERIFY(pie.isOpen());
            QVERIFY(!pie.held());
            QVERIFY(rec.activated.empty());
            QVERIFY(rec.closed.empty());
            QCOMPARE(rec.homeRequests, 0);
            // Activate-to-select now: moving anywhere chooses nothing, a stray
            // release chooses nothing, a click does.
            const PieGeometry g = pie.levels().front().geometry;
            for (double r : {g.radius - 10, g.radius + 500, 3000.0}) {
                pie.pointerMoved(pointAt(c, g.slices[5].center, r));
            }
            pie.pointerReleased(pointAt(c, g.slices[5].center, g.radius - 10));
            QVERIFY(rec.activated.empty());
            QVERIFY(pie.isOpen());
            const Point on = pointAt(c, g.slices[5].center, g.radius - 10);
            pie.pointerPressed(on);
            pie.pointerReleased(on);
            QCOMPARE(rec.activated.size(), 1u);
            QCOMPARE(joined(rec.activated.front()), std::string("5"));
        }
        {
            Recorder rec;
            PieStateMachine pie({}, rec.callbacks());
            pie.summon(testmenus::flat(8), c, screen, Mode::NodeChain, false, true);
            const PieGeometry g = pie.levels().front().geometry;
            pie.pointerMoved(pointAt(c, g.slices[2].center, g.radius - 10));
            QCOMPARE(pie.aimed().value_or(99), 2u);
            pie.pointerMoved({c.x + 3, c.y + 3});
            pie.pointerReleased({c.x + 3, c.y + 3});
            QVERIFY(!pie.isOpen());
            QCOMPARE(rec.closed.size(), 1u);
            QCOMPARE(int(rec.closed.front()), int(CloseReason::Cancelled));
            QVERIFY(rec.activated.empty());
        }
    }

    // IN-2 (audit 2026-12-06): a press that ends in another gesture (a touch
    // hold, a second finger) is cancelled, not released. held() is false at
    // once, nothing is chosen, opened or closed, and a later stray release
    // over a slice chooses nothing. Both for a press on the pie and for a
    // held summon.
    void pointerCancelledEndsThePressChoosingNothing()
    {
        const Point c{960, 540};
        for (const bool heldSummon : {false, true}) {
            Recorder rec;
            PieStateMachine pie({}, rec.callbacks());
            pie.summon(testmenus::deep(8, 2), c, screen, Mode::NodeChain, false, heldSummon);
            const PieGeometry g = pie.levels().front().geometry;
            const Point on = pointAt(c, g.slices[3].center, g.radius - 10);
            if (!heldSummon) {
                pie.pointerPressed(on);
            }
            pie.pointerMoved(on);
            QVERIFY(pie.held());
            pie.pointerCancelled();
            QVERIFY(!pie.held());
            QVERIFY(pie.isOpen());
            QCOMPARE(pie.levels().size(), 1u);
            QCOMPARE(pie.aimed().value_or(99), 3u); // the aim stays
            pie.pointerReleased(on);
            QVERIFY(rec.activated.empty());
            QVERIFY(rec.closed.empty());
            QCOMPARE(pie.levels().size(), 1u);
            pie.pointerMoved({c.x + 3, c.y + 3}); // back to the hub: no cancel-by-release either
            pie.pointerReleased({c.x + 3, c.y + 3});
            QVERIFY(pie.isOpen());
            pie.pointerCancelled(); // with nothing held: nothing happens
            QVERIFY(pie.isOpen());
            // A new click still works.
            pie.pointerPressed(on);
            pie.pointerReleased(on);
            QCOMPARE(pie.levels().size(), 2u);
        }
    }

    // PE-04 (audit 2026-12-06): a host that summons another pie from its
    // activated() or toggled() callback (a slice that opens the next pie)
    // keeps that pie open; no closed() follows for either.
    void summonFromACallbackStaysOpen()
    {
        for (const bool flip : {false, true}) {
            PieStateMachine *self = nullptr;
            int closes = 0;
            int summons = 0;
            Callbacks cb;
            const auto again = [&] {
                if (summons++ == 0) {
                    self->summon(testmenus::flat(3), {500, 500}, screen, Mode::NodeChain, false, false);
                }
            };
            cb.activated = [&](const std::vector<std::string> &, const MenuItem &) { again(); };
            cb.toggled = [&](const std::vector<std::string> &, const MenuItem &, bool) { again(); };
            cb.closed = [&](CloseReason) { ++closes; };
            PieStateMachine pie({}, cb);
            self = &pie;
            Menu m = testmenus::flat(4);
            if (flip) {
                m.root.items[0].control.type = ControlType::Flip;
                m.root.items[0].action = {};
            }
            pie.summon(m, {960, 540}, screen, Mode::NodeChain, false, true);
            const PieGeometry g = pie.levels().front().geometry;
            const Point on = pointAt({960, 540}, g.slices[0].center, g.radius - 10);
            pie.pointerMoved(on);
            pie.pointerReleased(on); // a held stroke: a flip would close too
            QCOMPARE(summons, 1);
            QVERIFY(pie.isOpen());
            QCOMPARE(pie.levels().front().item->items.size(), 3u); // the new pie
            QCOMPARE(closes, 0);
        }
    }

    // F-04 (home-search's swap): a host that swaps the pie out (or
    // dismisses it) from inside activated() or toggled() gets that one
    // closed() only, never a closed(Chosen) after it. Leaves, flips by a
    // stroke, and a confirmed pull.
    void closeFromACallbackClosesOnce()
    {
        for (int kind = 0; kind < 3; ++kind) {
            for (const bool swap : {true, false}) {
                PieStateMachine *self = nullptr;
                std::vector<CloseReason> closes;
                Callbacks cb;
                const auto leave = [&] {
                    swap ? self->swapOut() : self->dismiss();
                };
                cb.activated = [&](const std::vector<std::string> &, const MenuItem &) { leave(); };
                cb.toggled = [&](const std::vector<std::string> &, const MenuItem &, bool) { leave(); };
                cb.closed = [&](CloseReason r) { closes.push_back(r); };
                PieStateMachine pie({}, cb);
                self = &pie;
                pie.setControlsAvailable(true);
                Menu m = testmenus::flat(4);
                if (kind == 1) {
                    m.root.items[0].control.type = ControlType::Flip;
                    m.root.items[0].action = {};
                } else if (kind == 2) {
                    m.root.items[0].control.type = ControlType::Pull;
                }
                pie.summon(m, {960, 540}, screen, Mode::NodeChain, false, true);
                if (kind == 2) {
                    QVERIFY(pie.confirmPull(0));
                } else {
                    const PieGeometry g = pie.levels().front().geometry;
                    const Point on = pointAt({960, 540}, g.slices[0].center, g.radius - 10);
                    pie.pointerMoved(on);
                    pie.pointerReleased(on); // a held stroke: a flip closes too
                }
                QVERIFY(!pie.isOpen());
                QCOMPARE(closes.size(), 1u);
                QCOMPARE(int(closes.front()), int(swap ? CloseReason::Swap : CloseReason::Dismissed));
            }
        }
    }

    // PE-11: step() is a Q_INVOKABLE; a huge or INT_MIN delta is one round at
    // most and lands where the same number of single steps would.
    void stepWithAnExtremeDelta()
    {
        Menu m = testmenus::flat(6);
        m.root.items[2].enabled = false; // five enabled slots
        for (const int delta : {std::numeric_limits<int>::max(), std::numeric_limits<int>::min(), 7, -7, 5, -5, 1, -1}) {
            PieStateMachine big;
            big.summon(m, {960, 540}, screen, Mode::NodeChain, false, false);
            QElapsedTimer t;
            t.start();
            big.step(delta);
            QVERIFY(t.elapsed() < 50);
            QVERIFY(big.aimed().has_value());
            // The same as (|delta| - 1) mod 5 + 1 single steps.
            const long long k = 1 + ((delta > 0 ? (long long)delta : -(long long)delta) - 1) % 5;
            PieStateMachine one;
            one.summon(m, {960, 540}, screen, Mode::NodeChain, false, false);
            for (long long s = 0; s < k; ++s) {
                one.step(delta > 0 ? 1 : -1);
            }
            QCOMPARE(big.aimed(), one.aimed());
        }
    }

    // LW-51 (live walk, 2026-12-06): a quick-select on a dimmed slice runs
    // nothing, but the hub names the slice and its line (why it is dimmed)
    // until the next move or intent, so the key is seen to have landed.
    void quickSelectOnADimmedSliceShowsWhy()
    {
        Menu m = testmenus::flat(4);
        m.root.items[2].enabled = false;
        m.root.items[2].shortcut = "M";
        m.root.items[2].label = "Music";
        m.root.items[2].description = "Comes after release 1";
        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        pie.summon(m, {960, 540}, screen, Mode::NodeChain, true);
        QVERIFY(!pie.quickSelect("M"));
        QVERIFY(pie.isOpen());
        QVERIFY(rec.activated.empty());
        QVERIFY(!pie.aimed());
        QCOMPARE(pie.refused().value_or(99), 2u);
        QCOMPARE(pie.hubLabel(), std::string("Music"));
        QCOMPARE(pie.hubDescription(), std::string("Comes after release 1"));
        // The next intent clears it: the hub reads the pie again.
        pie.step(1);
        QVERIFY(!pie.refused());
        QCOMPARE(pie.hubLabel(), std::string("Item 0"));
        QVERIFY(!pie.quickSelect("M"));
        // A hand that rests on the mouse does not wipe it away; leaving the
        // hub does.
        pie.pointerMoved({960 + 3, 540});
        QCOMPARE(pie.refused().value_or(99), 2u);
        pie.pointerMoved({960 + 100, 540});
        QVERIFY(!pie.refused());
        pie.forgetRefused(); // nothing to forget
        QCOMPARE(pie.aimed().value_or(99), 1u);
        // An enabled slice's shortcut still chooses at once.
        m.root.items[1].shortcut = "B";
        pie.summon(m, {960, 540}, screen, Mode::NodeChain, true);
        QVERIFY(pie.quickSelect("B"));
        QCOMPARE(rec.activated.size(), 1u);
    }

    // Motion study "A slice that can't be used says why" (the maintainer,
    // 2026-12-16): a click, a tap or a stroke that ends on a dimmed slice
    // does what its shortcut does.
    void aDimmedSliceThatIsClickedSaysWhy()
    {
        Menu m = testmenus::flat(4);
        m.root.items[2].enabled = false;
        m.root.items[2].label = "Music";
        m.root.items[2].description = "Nothing is playing";
        Recorder rec;
        Callbacks cb = rec.callbacks();
        std::vector<std::size_t> refused;
        PieStateMachine pie;
        cb.refused = [&](std::size_t slice) {
            QCOMPARE(pie.hubLabel(), std::string("Music")); // known before it is told
            refused.push_back(slice);
        };
        pie.setCallbacks(cb);
        const Point hub{960, 540};
        const Point music{960, 540 + 100};
        const Point right{960 + 100, 540};
        pie.summon(m, hub, screen, Mode::NodeChain, true);
        pie.pointerMoved(music);
        QVERIFY(!pie.refused()); // aiming says nothing (rule 2.28)
        pie.pointerPressed(music);
        pie.pointerReleased(music);
        QCOMPARE(refused, std::vector<std::size_t>{2});
        QVERIFY(pie.isOpen());
        QVERIFY(rec.activated.empty());
        QVERIFY(!pie.aimed());
        QCOMPARE(pie.refusedItem()->label, std::string("Music"));
        QCOMPARE(pie.hubDescription(), std::string("Nothing is playing"));
        // It stays while the pointer does, and through a second click, which
        // is told anew.
        pie.pointerMoved({music.x + 4, music.y});
        QCOMPARE(pie.hubLabel(), std::string("Music"));
        pie.pointerPressed(music);
        QCOMPARE(pie.hubLabel(), std::string("Music"));
        pie.pointerReleased(music);
        QCOMPARE(refused.size(), 2u);
        // Elsewhere it goes; there the aim is as ever.
        pie.pointerMoved(right);
        QVERIFY(!pie.refused());
        QCOMPARE(pie.aimed().value_or(99), 1u);
        // Back on it, and its time runs out.
        pie.pointerMoved(music);
        pie.pointerPressed(music);
        pie.pointerReleased(music);
        pie.forgetRefused();
        QVERIFY(!pie.refused());
        QCOMPARE(pie.hubLabel(), std::string("Flat"));
        // A press on another slice is about that one.
        pie.pointerPressed(music);
        pie.pointerReleased(music);
        pie.pointerPressed(right);
        QVERIFY(!pie.refused());
        pie.pointerReleased(right);
        QCOMPARE(rec.activated.size(), 1u);

        // One stroke from the summon that ends on it.
        refused.clear();
        pie.summon(m, hub, screen, Mode::NodeChain, true, true);
        pie.pointerMoved(music);
        pie.pointerReleased(music);
        QCOMPARE(refused, std::vector<std::size_t>{2});
        QVERIFY(pie.isOpen());

        // A gap is nothing at all, and says nothing.
        refused.clear();
        m.root.items[2] = {};
        m.root.items[2].gap = true;
        pie.summon(m, hub, screen, Mode::NodeChain, true);
        pie.pointerPressed(music);
        pie.pointerReleased(music);
        QVERIFY(refused.empty());
        QVERIFY(!pie.refused());
    }

    // Windows' e2e (close-pulled-past-the-rim): a category whose level holds
    // a pull slice (Close), opened toward each screen edge, is placed so that
    // every pull can be dragged past its rim to the notch on screen.
    void pullLevelLeavesRoomForThePull()
    {
        // Summoned in the middle of a square 800 px screen, each category's
        // level lands about 195 px from its edge: room for the rim, not for
        // the pull (on main it opened as a whole pie, its notch off screen).
        const Rect small{0, 0, 800, 800};
        Menu m = testmenus::flat(4);
        for (MenuItem &category : m.root.items) {
            category.action = {};
            category.items = testmenus::leaves(category.id + ".", 3);
            category.items[0].id = "close";
            category.items[0].control.type = ControlType::Pull;
        }
        // The category toward each edge (up, right, down, left) clicked mid-band.
        const std::vector<std::pair<Point, std::size_t>> cases{{{400, 400}, 0}, {{400, 400}, 1}, {{400, 400}, 2}, {{400, 400}, 3}};
        for (const auto &[at, slice] : cases) {
            PieStateMachine pie;
            pie.setControlsAvailable(true);
            pie.summon(m, at, small, Mode::NodeChain, false, false);
            const PieGeometry &root = pie.levels().front().geometry;
            const Point p = pointAt(root.center, sliceFor(root, slice)->center, (root.hubRadius + root.radius) / 2);
            pie.pointerPressed(p);
            pie.pointerReleased(p);
            QCOMPARE(pie.levels().size(), 2u);
            const PieGeometry &g = pie.levels().back().geometry;
            const SliceGeometry *close = sliceFor(g, 0);
            QVERIFY(close);
            // Reachable in at least one direction: the rotating pull turns
            // Close toward the pointer (decision 17 refined, 2026-12-10).
            const double farthest = std::hypot(std::max(g.center.x, small.width - g.center.x), std::max(g.center.y, small.height - g.center.y));
            QVERIFY2(farthest >= g.radius + 150, // tick-tock-controls' notch
                     qPrintable(QStringLiteral("slice %1: centre %2,%3").arg(slice).arg(g.center.x).arg(g.center.y)));
        }
    }

    // A control has its own zoom (the maintainer, 2026-12-16: "Zoom values
    // for controls should only affect the control that's been zoomed, not the
    // pie"): every control type, opened from a whole pie, fans at edges and
    // corners and a fan a host anchors, with the two at different zooms.
    void controlsHaveTheirOwnZoom_data()
    {
        QTest::addColumn<int>("type");
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        QTest::addColumn<int>("form");
        QTest::addColumn<bool>("anchored");
        const std::pair<const char *, ControlType> types[] = {{"dial", ControlType::Dial},
                                                              {"detent dial", ControlType::DetentDial},
                                                              {"colour wheel", ControlType::ColorWheel},
                                                              {"hub pad", ControlType::HubPad},
                                                              {"reel", ControlType::Reel},
                                                              {"long level", ControlType::None}};
        for (const auto &[name, type] : types) {
            const auto row = [&, n = name, t = type](const char *where, double x, double y, PieForm form, bool anchored = false) {
                QTest::addRow("%s, %s", n, where) << int(t) << x << y << int(form) << anchored;
            };
            row("whole pie", 960, 540, PieForm::Full);
            row("bottom edge", 960, 1060, PieForm::EdgeFan);
            row("left edge", 20, 540, PieForm::EdgeFan);
            row("corner", 1900, 20, PieForm::CornerFan);
            row("anchored fan", 960, 1080, PieForm::EdgeFan, true);
        }
    }

    void controlsHaveTheirOwnZoom()
    {
        QFETCH(int, type);
        QFETCH(double, x);
        QFETCH(double, y);
        QFETCH(int, form);
        QFETCH(bool, anchored);
        Menu m = testmenus::flat(4);
        MenuItem &item = m.root.items[1];
        item.action = {};
        item.control.type = ControlType(type);
        if (item.control.type == ControlType::Reel || item.control.type == ControlType::None) {
            item.items = testmenus::leaves("r", 12);
        } else {
            item.control.binding = "output-volume";
        }
        Anchor anchor;
        anchor.form = PieForm::EdgeFan;
        anchor.spanStart = 270;
        anchor.anchorRadius = 40;
        const auto same = [](const PieGeometry &a, const PieGeometry &b) {
            bool slices = a.slices.size() == b.slices.size();
            for (std::size_t i = 0; slices && i < a.slices.size(); ++i) {
                slices = a.slices[i].from == b.slices[i].from && a.slices[i].to == b.slices[i].to && a.slices[i].enabled == b.slices[i].enabled;
            }
            return slices && a.form == b.form && a.center.x == b.center.x && a.center.y == b.center.y && a.radius == b.radius && a.hubRadius == b.hubRadius
                && a.innerRadius == b.innerRadius && a.spanStart == b.spanStart;
        };
        for (const double pieZoom : {0.8, 1.0, 1.25}) {
            PieStateMachine pie;
            int changed = 0, moved = 0;
            Callbacks cb;
            cb.changed = [&] {
                ++changed;
            };
            cb.controlGeometryChanged = [&] {
                ++moved;
            };
            pie.setCallbacks(cb);
            pie.setControlsAvailable(true);
            pie.setSeparateControlZoom(true);
            pie.summon(m, {x, y}, screen, Mode::NodeChain, false, false, pieZoom, anchored ? std::optional<Anchor>(anchor) : std::nullopt);
            const PieGeometry before = pie.levels().back().geometry;
            QCOMPARE(int(before.form), form);
            QVERIFY(!pie.openControl());
            pie.step(1);
            pie.step(1);
            moved = 0;
            pie.select();
            QVERIFY(pie.controlActive());
            QCOMPARE(pie.openControl(), pie.levels().back().item);
            // Never zoomed: the size of the pie it opened from, so no jump.
            QCOMPARE(moved, 1);
            QCOMPARE(pie.controlZoom(), pieZoom);
            const PieGeometry entry = pie.levels().back().geometry;
            QCOMPARE(pie.controlGeometry().center.x, entry.center.x);
            QCOMPARE(pie.controlGeometry().center.y, entry.center.y);
            QCOMPARE(pie.controlGeometry().radius, entry.radius);
            QCOMPARE(pie.controlGeometry().hubRadius, entry.hubRadius);

            // Zoomed: only the control changes, and only its own notice comes.
            changed = moved = 0;
            for (int i = 1; i <= 4; ++i) {
                pie.zoomBy(1);
                QCOMPARE(moved, i);
            }
            pie.zoomBy(-1);
            const double z = pieZoom * std::pow(1.12, 3);
            QCOMPARE(changed, 0);
            QCOMPARE(moved, 5);
            QCOMPARE(pie.controlZoom(), z);
            QCOMPARE(pie.zoom(), pieZoom);
            QVERIFY(same(pie.levels().front().geometry, before));
            QVERIFY(same(pie.levels().back().geometry, entry));
            const PieGeometry c = pie.controlGeometry();
            QCOMPARE(c.radius, pie.metrics().radius * z);
            QCOMPARE(c.hubRadius, pie.metrics().hubRadius * z);
            const double reach = c.radius + pie.metrics().rimOverhang * z;
            QVERIFY(c.center.x - reach >= -1e-6 && c.center.y - reach >= -1e-6 && c.center.x + reach <= screen.width + 1e-6
                    && c.center.y + reach <= screen.height + 1e-6);

            // The pie zoomed meanwhile (the settings page): not this control.
            pie.setZoom(pieZoom * 1.5);
            QCOMPARE(pie.controlZoom(), z);
            QCOMPARE(pie.controlGeometry().radius, c.radius);
            pie.setZoom(pieZoom);
            QVERIFY(same(pie.levels().back().geometry, entry));

            // Back: the pie exactly as it was, and zoomable on its own.
            pie.back();
            QVERIFY(!pie.controlActive());
            QVERIFY(same(pie.levels().back().geometry, before));
            QCOMPARE(pie.zoom(), pieZoom);
            changed = 0;
            pie.zoomBy(1);
            QCOMPARE(pie.zoom(), pieZoom * 1.12);
            QCOMPARE(changed, 1);
        }
    }

    // What a control's zoom starts from, its limits, and a host that does not
    // tell the two apart.
    void controlZoomStartsLimitsAndOldHosts()
    {
        Menu m = testmenus::flat(4);
        m.root.items[0].action = {};
        m.root.items[0].control = {ControlType::Dial, "output-volume"};
        const auto summon = [&](PieStateMachine &pie, double zoom) {
            pie.setControlsAvailable(true);
            pie.summon(m, {960, 540}, screen, Mode::NodeChain, false, false, zoom);
            pie.step(1);
            pie.select();
            return pie.controlActive();
        };
        // Remembered: asked for when it opens, with what it has already.
        {
            PieStateMachine pie;
            std::optional<double> stored = 2.0;
            int changed = 0;
            Callbacks cb;
            cb.controlZoomFor = [&](const MenuItem &control, std::optional<double>) {
                return control.control.binding == "output-volume" ? stored : std::nullopt;
            };
            cb.changed = [&] {
                ++changed;
                // Already right when the opening is announced.
                if (pie.controlActive()) {
                    QCOMPARE(pie.controlGeometry().radius, pie.metrics().radius * pie.controlZoom());
                }
            };
            pie.setCallbacks(cb);
            pie.setSeparateControlZoom(true);
            QVERIFY(summon(pie, 1.0));
            QCOMPARE(pie.controlZoom(), 2.0);
            QCOMPARE(pie.zoom(), 1.0);
            // Reset: the pie's size again, whatever that is.
            changed = 0;
            pie.setControlZoom(std::nullopt);
            QCOMPARE(pie.controlZoom(), 1.0);
            QCOMPARE(changed, 0);
            pie.setZoom(1.5);
            QCOMPARE(pie.controlZoom(), 1.5);
            // A value that is none is ignored, one past a limit is clamped.
            pie.setControlZoom(std::nan(""));
            QCOMPARE(pie.controlZoom(), 1.5);
            pie.setControlZoom(99);
            QCOMPARE(pie.controlZoom(), pie.metrics().maxZoom);
            // Opened again with another value stored.
            pie.back();
            stored = 0.75;
            pie.select();
            QCOMPARE(pie.controlZoom(), 0.75);
        }
        // A notch that meets a limit leaves a control never zoomed as it was.
        {
            PieStateMachine pie;
            pie.setSeparateControlZoom(true);
            QVERIFY(summon(pie, 3.0));
            pie.zoomBy(1);
            QVERIFY(!pie.levels().back().ownZoom);
            pie.zoomBy(-1);
            QVERIFY(pie.levels().back().ownZoom.has_value());
            QCOMPARE(pie.controlZoom(), 3.0 / 1.12);
        }
        // Not separate (the default): one zoom for both, and the levels and
        // the control's own geometry agree, as a reader that knows only
        // `zoom` expects.
        {
            PieStateMachine pie;
            int changed = 0;
            Callbacks cb;
            cb.changed = [&] {
                ++changed;
            };
            pie.setCallbacks(cb);
            QVERIFY(!pie.separateControlZoom());
            QVERIFY(summon(pie, 1.0));
            changed = 0;
            pie.zoomBy(2);
            QCOMPARE(changed, 1);
            QCOMPARE(pie.zoom(), 1.12 * 1.12);
            QCOMPARE(pie.controlZoom(), pie.zoom());
            QCOMPARE(pie.levels().back().geometry.radius, pie.metrics().radius * pie.zoom());
            QCOMPARE(pie.controlGeometry().radius, pie.levels().back().geometry.radius);
            pie.setControlZoom(2.5); // not this host's
            QCOMPARE(pie.controlZoom(), pie.zoom());
            // Turned on with a control open, and off again.
            pie.setSeparateControlZoom(true);
            pie.zoomBy(1);
            QCOMPARE(pie.zoom(), 1.12 * 1.12);
            QVERIFY(pie.controlZoom() > pie.zoom());
            pie.setSeparateControlZoom(false);
            QCOMPARE(pie.controlZoom(), pie.zoom());
        }
    }

    // A reel keeps its own zoom under a submenu opened from it, which opens
    // at the pie's; and near an edge a control grows inward and comes back.
    void aReelUnderASubmenuAndNearAnEdge()
    {
        Menu m = testmenus::flat(1);
        m.root.items[0].action = {};
        m.root.items[0].items = testmenus::leaves("r", 12);
        m.root.items[0].items[3].action = {};
        m.root.items[0].items[3].items = testmenus::leaves("s", 3);
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        pie.setSeparateControlZoom(true);
        pie.summon(m, {200, 540}, screen, Mode::NodeChain, false, false, 1.0);
        const Point at = pie.levels().back().geometry.center;
        pie.step(1);
        pie.select();
        QVERIFY(pie.controlActive());
        QCOMPARE(pie.controlGeometry().center.x, at.x);
        pie.zoomBy(5);
        const PieGeometry grown = pie.controlGeometry();
        QVERIFY(grown.center.x > at.x); // moved in from the edge
        pie.chooseItem(3);
        QVERIFY(!pie.controlActive());
        QCOMPARE(pie.levels().back().geometry.radius, pie.metrics().radius);
        QCOMPARE(pie.controlZoom(), 1.0); // none open: the pie's
        pie.back();
        QVERIFY(pie.controlActive());
        QCOMPARE(pie.controlGeometry().radius, grown.radius);
        QCOMPARE(pie.controlGeometry().center.x, grown.center.x);
        pie.zoomBy(-5);
        QVERIFY(std::fabs(pie.controlGeometry().center.x - at.x) < 1e-9);
        QVERIFY(std::fabs(pie.controlZoom() - 1.0) < 1e-12);
    }

    // The rotating pull (decision 17 refined, the maintainer, 2026-12-10):
    // while a pull slice is pulled, the ring turns so the slice points at the
    // pointer, every move; the hub does not turn; confirm or cancel turns it
    // back to its own angles exactly.
    void rotatingPullTracksThePointer()
    {
        Menu m = testmenus::flat(4); // up, right, down, left
        m.root.items[2].control.type = ControlType::Pull; // the bottom slot
        PieStateMachine pie;
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.setControlsAvailable(true);
        pie.summon(m, {960, 540}, screen, Mode::NodeChain, false, false);
        const PieGeometry before = pie.levels().back().geometry;
        for (double a = 0; a < 360; a += 7.5) {
            QVERIFY(pie.setPullAngle(2, a));
            const Level &l = pie.levels().back();
            const PieGeometry &g = l.geometry;
            const QString where = QStringLiteral("pointer at %1 deg").arg(a);
            QVERIFY2(std::fabs(std::remainder(sliceFor(g, 2)->center - a, 360.0)) < 1e-9, qPrintable(where));
            QVERIFY2(std::fabs(std::remainder(l.rotation - (a - 180), 360.0)) < 1e-9, qPrintable(where));
            for (std::size_t i = 0; i < 4; ++i) { // the whole ring turns as one
                const double turned = std::remainder(sliceFor(g, i)->center - before.slices[i].center, 360.0);
                QVERIFY2(std::fabs(std::remainder(turned - l.rotation, 360.0)) < 1e-9, qPrintable(where));
                QVERIFY2(std::fabs(g.slices[i].to - g.slices[i].from - 90) < 1e-9, qPrintable(where));
            }
            QCOMPARE(g.center.x, before.center.x); // the hub stays
            QCOMPARE(g.center.y, before.center.y);
            QCOMPARE(g.hubRadius, before.hubRadius);
            // The pointer out that way aims the pulled slice, so the pull is not dropped.
            pie.pointerMoved(pointAt(g.center, a, g.radius + 30));
            QVERIFY2(pie.aimed() == std::optional<std::size_t>(2), qPrintable(where));
        }
        // Cancel: back to its own angles exactly; twice is the same as once.
        pie.endPull();
        pie.endPull();
        const PieGeometry &after = pie.levels().back().geometry;
        QCOMPARE(pie.levels().back().rotation, 0.0);
        for (std::size_t i = 0; i < 4; ++i) {
            QVERIFY(std::fabs(after.slices[i].from - before.slices[i].from) < 1e-9);
            QVERIFY(std::fabs(after.slices[i].to - before.slices[i].to) < 1e-9);
            QVERIFY(std::fabs(after.slices[i].center - before.slices[i].center) < 1e-9);
        }
        QVERIFY(pie.isOpen());
        QVERIFY(rec.activated.empty());

        // A zoom step during the pull keeps the turn; Back ends it.
        QVERIFY(pie.setPullAngle(2, 45));
        pie.zoomBy(1);
        QVERIFY(std::fabs(sliceFor(pie.levels().back().geometry, 2)->center - 45) < 1e-9);
        pie.back();
        QVERIFY(!pie.isOpen()); // the root: Back closes

        // Only an enabled pull slice of a pie or fan turns, and only with controls.
        PieStateMachine other;
        other.setControlsAvailable(true);
        other.summon(m, {960, 540}, screen, Mode::NodeChain, false, false);
        QVERIFY(!other.setPullAngle(0, 90)); // a plain slice
        QVERIFY(!other.setPullAngle(9, 90)); // no such slice
        QVERIFY(!other.setPullAngle(2, std::nan("")));
        QCOMPARE(other.levels().back().rotation, 0.0);
        other.setControlsAvailable(false);
        QVERIFY(!other.setPullAngle(2, 90));
        Menu dimmed = m;
        dimmed.root.items[2].enabled = false;
        PieStateMachine off;
        off.setControlsAvailable(true);
        off.summon(dimmed, {960, 540}, screen, Mode::NodeChain, false, false);
        QVERIFY(!off.setPullAngle(2, 90));
        PieStateMachine list;
        list.setControlsAvailable(true);
        list.summon(m, {960, 540}, screen, Mode::NodeChain, false, false, 1.0, std::nullopt, SummonForm::List);
        QVERIFY(!list.setPullAngle(2, 90));
    }

    // Confirm with the ring turned: the action runs, the pie closes, and a
    // pie at the bottom edge confirms by pulling upward, where its notch has
    // room (the destructive slot points down, at the edge).
    void rotatingPullConfirmsUpwardAtTheBottom()
    {
        Menu m = testmenus::flat(4);
        m.root.items[2].control.type = ControlType::Pull; // down
        for (const double zoom : {1.0, 2.0}) {
            PieStateMachine pie;
            Recorder rec;
            pie.setCallbacks(rec.callbacks());
            pie.setControlsAvailable(true);
            const Point at{960, 1080 - (150 + 25) * zoom}; // room for the rim, not for the pull below it
            pie.summon(m, at, screen, Mode::NodeChain, false, false, zoom);
            const PieGeometry &g = pie.levels().back().geometry;
            QCOMPARE(int(g.form), int(PieForm::Full)); // a pull no longer makes it a fan
            const double notchFrom = g.radius + 150 * zoom; // tick-tock-controls' notch
            QVERIFY(g.center.y + notchFrom > screen.height); // straight down: off screen
            // Pulled upward: the slice turns up, and its notch lies on screen.
            QVERIFY(pie.setPullAngle(2, 0));
            QVERIFY(std::fabs(sliceFor(pie.levels().back().geometry, 2)->center) < 1e-9);
            QVERIFY(g.center.y - notchFrom >= 0);
            QVERIFY(pie.confirmPull(2));
            QCOMPARE(rec.activated.size(), 1u);
            QCOMPARE(rec.activated.front().back(), m.root.items[2].id);
            QVERIFY(!pie.isOpen());
            QCOMPARE(pie.levels().empty() ? 0.0 : pie.levels().back().rotation, 0.0); // closed: turned back
        }
    }

    // Child rings near an edge: an arc that would run off the screen (with
    // the look's overhang) turns until it fits, at each edge and zoom, no
    // further for a pull slice; every slice is still aimed where drawn.
    void childRingArcsStayOnScreen()
    {
        Menu m = testmenus::deep(8, 2);
        for (MenuItem &category : m.root.items) {
            category.items.resize(4);
            category.items[0].control.type = ControlType::Pull;
        }
        const std::vector<std::pair<Point, std::size_t>> cases{
            {{960, 1080 - 180}, 4}, {{960, 180}, 0}, {{180, 540}, 6}, {{1920 - 180, 540}, 2}, {{180, 180}, 7}};
        for (const bool pulls : {false, true}) {
            for (const double zoom : {1.0, 1.4}) {
                for (const auto &[at, slice] : cases) {
                    PieStateMachine pie;
                    pie.setControlsAvailable(pulls);
                    pie.summon(m, at, screen, Mode::ChildRing, false, false, zoom);
                    pie.step(int(slice) + 1);
                    pie.select();
                    QCOMPARE(pie.levels().size(), 2u);
                    const PieGeometry &ring = pie.levels().back().geometry;
                    if (ring.form != PieForm::Arc) {
                        continue; // a whole ring or a list: not an arc to turn
                    }
                    const double reach = pie.metrics().rimOverhang * zoom;
                    if (pulls) { // where it would be without one
                        PieStateMachine plain;
                        Menu none = m;
                        for (MenuItem &category : none.root.items) {
                            category.items[0].control.type = ControlType::None;
                        }
                        plain.summon(none, at, screen, Mode::ChildRing, false, false, zoom);
                        plain.step(int(slice) + 1);
                        plain.select();
                        QCOMPARE(ring.spanStart, plain.levels().back().geometry.spanStart);
                    }
                    for (const SliceGeometry &s : ring.slices) {
                        for (const double a : {s.from, s.center, s.to}) {
                            const Point p = pointAt(ring.center, a, ring.radius + reach);
                            QVERIFY2(p.x >= -1e-6 && p.y >= -1e-6 && p.x <= screen.width + 1e-6 && p.y <= screen.height + 1e-6,
                                     qPrintable(QStringLiteral("at %1,%2 zoom %3 pulls %4: %5 deg").arg(at.x).arg(at.y).arg(zoom).arg(pulls).arg(a)));
                        }
                        pie.pointerMoved(pointAt(ring.center, s.center, (ring.innerRadius + ring.radius) / 2));
                        if (pie.levels().back().item->items[s.index].enabled && (pulls || s.index != 0)) {
                            QCOMPARE(pie.aimed().value_or(99), s.index);
                        }
                    }
                }
            }
        }
    }

    // LW-70 (the Timepiece's live walk): a submenu of a pie anchored on the
    // clock at the bottom edge opens as a whole pie on screen, clear of the
    // clock, whichever slice opened it (also one pointing along the edge);
    // never a fan pressed against the edge the band runs along.
    void anchoredPieSubmenuOpensClearOfTheHost()
    {
        const Rect small{0, 0, 1366, 768};
        Anchor a;
        a.form = PieForm::EdgeFan;
        a.spanStart = 270; // left, up, right
        a.anchorRadius = 40; // the clock
        Menu m = testmenus::deep(5, 2);
        for (const double zoom : {1.0, 1.4}) {
            for (std::size_t slice = 0; slice < 5; ++slice) {
                PieStateMachine pie;
                const Point apex{683, 740};
                pie.summon(m, apex, small, Mode::NodeChain, false, false, zoom, a);
                // A copy: opening a submenu may move the levels.
                const PieGeometry root = pie.levels().front().geometry;
                const Point p = pointAt(apex, sliceFor(root, slice)->center, (root.anchorRadius + root.radius) / 2);
                pie.pointerPressed(p);
                pie.pointerReleased(p);
                QCOMPARE(pie.levels().size(), 2u);
                const PieGeometry &g = pie.levels().back().geometry;
                const QString where = QStringLiteral("zoom %1, slice %2").arg(zoom).arg(slice);
                QVERIFY2(g.form == PieForm::Full, qPrintable(where));
                const double reach = g.radius + pie.metrics().rimOverhang * zoom;
                QVERIFY2(g.center.x - reach >= -1e-6 && g.center.y - reach >= -1e-6 && g.center.x + reach <= small.width + 1e-6
                             && g.center.y + reach <= small.height + 1e-6,
                         qPrintable(where));
                // The clock is clear of the rim and what is drawn past it (LW-70, 05c).
                QVERIFY2(distance(g.center, apex) >= root.anchorRadius + reach + pie.metrics().hubEdgeMargin - 1e-6, qPrintable(where));
            }
        }
    }

    // LW-70 (the Timepiece, live screenshot 05c): with the host's footprint
    // given (Anchor::hostRect: the clock and its band), a submenu opened as a
    // pie keeps its rim and overhang clear of it, also one opened along the
    // band (Move, the leftmost slice at bottom-centre); at bottom-centre and
    // in a corner, at two zooms, with a pull slice or without.
    void anchoredPieSubmenuClearsTheHostRect()
    {
        const Rect small{0, 0, 1366, 768};
        struct Case {
            const char *name;
            PieForm form;
            double spanStart;
            Point apex;
            Rect host;
        };
        const Case cases[] = {
            {"bottom-centre", PieForm::EdgeFan, 270, {683, 740}, {0, 712, 1366, 56}}, // the band along the bottom
            {"bottom-left corner", PieForm::CornerFan, 0, {0, 768}, {0, 712, 1366, 56}},
            {"top-right corner", PieForm::CornerFan, 180, {1366, 0}, {1310, 0, 56, 768}}, // a band down the right
        };
        for (const Case &k : cases) {
            Anchor a;
            a.form = k.form;
            a.spanStart = k.spanStart;
            a.anchorRadius = 40;
            a.hostRect = k.host;
            const std::size_t n = k.form == PieForm::CornerFan ? 3 : 5;
            Menu m = testmenus::deep(n, 2);
            for (const bool pulled : {false, true}) {
                if (pulled) {
                    for (MenuItem &item : m.root.items) {
                        for (MenuItem &child : item.items) {
                            child.control.type = ControlType::Pull;
                        }
                    }
                }
                for (const double zoom : {1.0, 1.4}) {
                    for (std::size_t slice = 0; slice < n; ++slice) {
                        PieStateMachine pie;
                        pie.setControlsAvailable(pulled);
                        pie.summon(m, k.apex, small, Mode::NodeChain, false, false, zoom, a);
                        // A copy: opening a submenu may move the levels.
                        const PieGeometry root = pie.levels().front().geometry;
                        const Point p = pointAt(k.apex, sliceFor(root, slice)->center, (root.anchorRadius + root.radius) / 2);
                        pie.pointerPressed(p);
                        pie.pointerReleased(p);
                        QCOMPARE(pie.levels().size(), 2u);
                        const PieGeometry &g = pie.levels().back().geometry;
                        const QString where = QStringLiteral("%1, zoom %2, slice %3%4").arg(QString::fromLatin1(k.name)).arg(zoom).arg(slice).arg(pulled ? QStringLiteral(", pull") : QString());
                        QVERIFY2(g.form == PieForm::Full, qPrintable(where));
                        const Metrics &mm = pie.metrics();
                        const double reach = g.radius + mm.rimOverhang * zoom;
                        QVERIFY2(g.center.x - reach >= -1e-6 && g.center.y - reach >= -1e-6 && g.center.x + reach <= small.width + 1e-6
                                     && g.center.y + reach <= small.height + 1e-6,
                                 qPrintable(where + QStringLiteral(": off screen at %1,%2").arg(g.center.x).arg(g.center.y)));
                        QVERIFY2(distance(g.center, k.apex) >= root.anchorRadius + reach + mm.hubEdgeMargin - 1e-6, qPrintable(where));
                        const double dx = std::max({k.host.x - g.center.x, 0.0, g.center.x - (k.host.x + k.host.width)});
                        const double dy = std::max({k.host.y - g.center.y, 0.0, g.center.y - (k.host.y + k.host.height)});
                        QVERIFY2(std::hypot(dx, dy) >= reach + mm.hubEdgeMargin - 1e-6,
                                 qPrintable(where + QStringLiteral(": over the host at %1,%2").arg(g.center.x).arg(g.center.y)));
                    }
                }
            }
        }
    }

    // LW-70 (timepiece#136): a reel or control opened in the place of an
    // anchored fan (the Timepiece's Move, ten items, a reel) keeps its rim
    // and overhang clear of the host's rect and the clock's circle, on
    // screen, at bottom-centre and bottom-right; before, it sat over the band.
    void inPlaceLevelOfAnAnchoredPieClearsTheHost()
    {
        const Rect small{0, 0, 1366, 768};
        const Rect band{0, 712, 1366, 56};
        struct Case {
            const char *name;
            PieForm form;
            double spanStart;
            Point apex;
        };
        const Case cases[] = {
            {"bottom-centre", PieForm::EdgeFan, 270, {683, 740}},
            {"bottom-right", PieForm::CornerFan, 270, {1366, 768}},
        };
        Menu m = testmenus::flat(3);
        m.root.items[0].action = {};
        m.root.items[0].items = testmenus::leaves("move.", 10); // a reel of ten
        m.root.items[1].control.type = ControlType::Dial; // a control in place
        m.root.items[1].control.binding = "volume";
        for (const Case &k : cases) {
            Anchor a;
            a.form = k.form;
            a.spanStart = k.spanStart;
            a.anchorRadius = 40;
            a.hostRect = band;
            for (const double zoom : {1.0, 1.4}) {
                for (const std::size_t slice : {std::size_t(0), std::size_t(1)}) {
                    PieStateMachine pie;
                    pie.setControlsAvailable(true);
                    pie.summon(m, k.apex, small, Mode::NodeChain, false, false, zoom, a);
                    // A copy: opening a submenu may move the levels.
                    const PieGeometry root = pie.levels().front().geometry;
                    const Point p = pointAt(k.apex, sliceFor(root, slice)->center, (root.anchorRadius + root.radius) / 2);
                    pie.pointerPressed(p);
                    pie.pointerReleased(p);
                    QCOMPARE(pie.levels().size(), 2u);
                    QVERIFY(pie.levels().back().inPlace);
                    const PieGeometry &g = pie.levels().back().geometry;
                    const QString where = QStringLiteral("%1, zoom %2, %3 at %4,%5").arg(QString::fromLatin1(k.name)).arg(zoom).arg(slice == 0 ? QStringLiteral("reel") : QStringLiteral("dial")).arg(g.center.x).arg(g.center.y);
                    QVERIFY2(g.form == (slice == 0 ? PieForm::Reel : PieForm::Control), qPrintable(where));
                    const Metrics &mm = pie.metrics();
                    const double reach = g.radius + mm.rimOverhang * zoom;
                    QVERIFY2(g.center.x - reach >= -1e-6 && g.center.y - reach >= -1e-6 && g.center.x + reach <= small.width + 1e-6
                                 && g.center.y + reach <= small.height + 1e-6,
                             qPrintable(where + QStringLiteral(": off screen")));
                    QVERIFY2(distance(g.center, k.apex) >= root.anchorRadius + reach + mm.hubEdgeMargin - 1e-6, qPrintable(where + QStringLiteral(": over the clock")));
                    const double dx = std::max({band.x - g.center.x, 0.0, g.center.x - (band.x + band.width)});
                    const double dy = std::max({band.y - g.center.y, 0.0, g.center.y - (band.y + band.height)});
                    QVERIFY2(std::hypot(dx, dy) >= reach + mm.hubEdgeMargin - 1e-6, qPrintable(where + QStringLiteral(": over the band")));
                    // Back returns to the fan, where it was.
                    pie.back();
                    QCOMPARE(pie.levels().size(), 1u);
                    QCOMPARE(pie.levels().front().geometry.center.x, root.center.x);
                }
            }
        }
    }

    // The rule's own test: the pointer goes all over the screen and past it,
    // past every rim and commit distance, with no activate input. Nothing is
    // selected, run, flipped, opened or closed; a held summon chooses only on
    // its release. Pies, long levels, fans, hollow rings and lists, chains and
    // rings; open controls (and the pull past the rim) are outside the rule
    // (the maintainer, 2026-12-01) and are not driven here.
    void movementAloneNeverSelects()
    {
        Menu mixed = testmenus::deep(8, 3);
        mixed.root.items[1].control.type = ControlType::Flip; // a switch
        mixed.root.items[1].items.clear();
        mixed.root.items[3].control.type = ControlType::Pull; // a destructive slice
        mixed.root.items[3].items.clear();
        mixed.root.items[3].action.type = "test.remove";
        Anchor fan;
        fan.form = PieForm::EdgeFan;
        Anchor ring;
        ring.form = PieForm::Full;
        ring.hollow = true;
        ring.target = {900, 500, 64, 64};
        struct Case {
            const char *name;
            Menu menu;
            std::optional<Anchor> anchor;
            SummonForm form;
        };
        const std::vector<Case> cases = {{"pie", mixed, std::nullopt, SummonForm::Auto},
                                         {"long", testmenus::flat(14), std::nullopt, SummonForm::Auto},
                                         {"fan", mixed, fan, SummonForm::Auto},
                                         {"ring", mixed, ring, SummonForm::Auto},
                                         {"list", mixed, std::nullopt, SummonForm::List}};
        std::uint32_t seed = 20261201;
        const auto next = [&seed] {
            seed = seed * 1664525u + 1013904223u;
            return double(seed >> 8) / double(1u << 24);
        };
        for (const Case &k : cases) {
            for (const Mode mode : {Mode::NodeChain, Mode::ChildRing}) {
                for (const bool held : {false, true}) {
                    for (const bool controls : {false, true}) {
                        int activated = 0, toggled = 0, closed = 0, home = 0;
                        Callbacks cb;
                        cb.activated = [&](const std::vector<std::string> &, const MenuItem &) {
                            ++activated;
                        };
                        cb.toggled = [&](const std::vector<std::string> &, const MenuItem &, bool) {
                            ++toggled;
                        };
                        cb.closed = [&](CloseReason) {
                            ++closed;
                        };
                        cb.homeRequested = [&] {
                            ++home;
                        };
                        PieStateMachine pie({}, cb);
                        pie.setControlsAvailable(controls);
                        pie.summon(k.menu, {700, 500}, screen, mode, false, held, 1.0, k.anchor, k.form);
                        if (pie.controlActive()) {
                            continue; // a reel in the pie's place: a control, outside the rule
                        }
                        const PieGeometry g = pie.levels().front().geometry;
                        const double far = g.radius + 4 * pie.metrics().commitDistancePx();
                        for (int i = 0; i < 2000; ++i) {
                            Point p;
                            if (i % 3 == 0) {
                                // Straight out along a slice, past rim and commit distance.
                                const auto &sl = g.slices.empty() ? std::vector<SliceGeometry>{{}} : g.slices;
                                p = pointAt(g.center, sl[std::size_t(next() * double(sl.size())) % sl.size()].center, next() * far * 2);
                            } else {
                                p = {screen.x - 500 + next() * (screen.width + 1000), screen.y - 500 + next() * (screen.height + 1000)};
                            }
                            pie.pointerMoved(p);
                        }
                        const QByteArray what = QByteArray(k.name) + (mode == Mode::NodeChain ? " chain" : " rings") + (held ? " held" : "") + (controls ? " controls" : "");
                        QVERIFY2(activated == 0, what.constData());
                        QVERIFY2(toggled == 0, what.constData());
                        QVERIFY2(closed == 0, what.constData());
                        QVERIFY2(home == 0, what.constData());
                        QVERIFY2(pie.isOpen(), what.constData());
                        QVERIFY2(pie.levels().size() == 1, what.constData());
                    }
                }
            }
        }
    }

    // Decisions 31 and 32 (2026-12-01): every child pie in a node chain has a
    // Back slice in the back direction, toward the previous node, and a
    // slice that pointed back at the parent is rotated away from it.
    void childPiesHaveABackSlice()
    {
        // Off by default since the maintainer removed it for now; the code
        // stays behind Metrics::backSlice.
        QVERIFY(!Metrics{}.backSlice);
        Metrics withBack;
        withBack.backSlice = true;
        for (const int dir : {0, 1, 2, 3}) {
            Recorder rec;
            PieStateMachine pie(withBack, rec.callbacks());
            const Point c{960, 540};
            pie.summon(testmenus::deep(4, 2), c, screen, Mode::NodeChain, false, false);
            QVERIFY(!pie.levels().front().geometry.hasBack); // the root has none
            pie.step(1);
            for (int k = 0; k < dir; ++k) {
                pie.step(1);
            }
            pie.select(); // a key: past the rim in the slice's direction
            QCOMPARE(pie.levels().size(), 2u);
            const PieGeometry parent = pie.levels()[0].geometry;
            const PieGeometry g = pie.levels()[1].geometry;
            QVERIFY(g.hasBack);
            const double backAngle = angleOf(g.center, parent.center);
            QVERIFY(std::fabs(std::remainder(g.back.center - backAngle, 360.0)) < 1e-6);
            // Five equal sectors; the items keep their clockwise order, none
            // overlaps Back, and the item that pointed back moved away.
            QCOMPARE(g.slices.size(), 4u);
            QCOMPARE(g.back.to - g.back.from, 72.0);
            for (std::size_t i = 0; i < 4; ++i) {
                QVERIFY(std::fabs(std::remainder(g.slices[i].center - backAngle, 360.0)) >= 72.0 - 1e-6);
                const double next = g.slices[(i + 1) % 4].center;
                const double step = std::fmod(next - g.slices[i].center + 720.0, 360.0);
                QVERIFY2(step >= 72.0 - 1e-6 && step <= 144.0 + 1e-6, "clockwise order kept");
            }
            // Aiming Back names where it goes; clicking it goes back.
            const Point onBack = pointAt(g.center, g.back.center, (g.hubRadius + g.radius) / 2);
            pie.pointerMoved(onBack);
            QVERIFY(pie.backAimed());
            QVERIFY(!pie.aimed());
            QCOMPARE(pie.hubLabel(), std::string("Test root"));
            pie.pointerPressed(onBack);
            pie.pointerReleased(onBack);
            QCOMPARE(pie.levels().size(), 1u);
            QVERIFY(!pie.backAimed());
            QVERIFY(pie.isOpen());
            QVERIFY(rec.activated.empty());
        }

        // Select with Back aimed goes back too; stepping never lands on it.
        PieStateMachine pie(withBack);
        pie.summon(testmenus::deep(4, 2), {960, 540}, screen, Mode::NodeChain, false, false);
        pie.step(1);
        pie.select();
        for (int k = 0; k < 8; ++k) {
            pie.step(1);
            QVERIFY(!pie.backAimed());
        }
        const PieGeometry g = pie.levels().back().geometry;
        pie.pointerMoved(pointAt(g.center, g.back.center, g.radius - 5));
        QVERIFY(pie.backAimed());
        pie.select();
        QCOMPARE(pie.levels().size(), 1u);

        // Opened by a held summon's release, a press and release on it goes back.
        PieStateMachine stroke(withBack);
        stroke.summon(testmenus::deep(4, 3), {960, 540}, screen, Mode::NodeChain, false, true);
        const PieGeometry r = stroke.levels().front().geometry;
        const Point out = pointAt(r.center, r.slices[1].center, r.radius + stroke.metrics().commitDistancePx() + 5);
        stroke.pointerMoved(out);
        stroke.pointerReleased(out);
        QCOMPARE(stroke.levels().size(), 2u);
        const PieGeometry &sg = stroke.levels().back().geometry;
        const Point onBack2 = pointAt(sg.center, sg.back.center, sg.radius - 5);
        stroke.pointerMoved(onBack2);
        QCOMPARE(stroke.levels().size(), 2u); // aiming it does nothing
        stroke.pointerPressed(onBack2);
        stroke.pointerReleased(onBack2);
        QCOMPARE(stroke.levels().size(), 1u);

        // Child rings have none.
        PieStateMachine rings(withBack);
        rings.summon(testmenus::deep(4, 2), {960, 540}, screen, Mode::ChildRing, false, false);
        rings.step(1);
        rings.select();
        QCOMPARE(rings.levels().size(), 2u);
        QVERIFY(!rings.levels().back().geometry.hasBack);
    }

    // 2026-12-13 (the maintainer on the release candidate's Apps submenus:
    // "They should be even slices"): a child pie in a node chain keeps every
    // slice the same angle. The slice pointing back at the previous node is
    // no longer offset (decision 32's offset, Metrics::offsetBack, is off),
    // and the one in line with the stroke still points straight ahead.
    void childSlicesStayEvenAndInLine()
    {
        // Four items, opened upward: slice 2 points straight down, back.
        PieStateMachine four;
        four.summon(testmenus::deep(4, 2), {960, 540}, screen, Mode::NodeChain, false, false);
        four.step(1);
        four.select(); // slice 0, up
        const PieGeometry &g = four.levels().back().geometry;
        QVERIFY(!g.hasBack);
        QCOMPARE(g.slices.size(), 4u);
        for (std::size_t i = 0; i < 4; ++i) {
            QCOMPARE(g.slices[i].center, 90.0 * double(i)); // the one in line (0) included
            QCOMPARE(g.slices[i].to - g.slices[i].from, 90.0);
        }
    }

    // Every item slice of a submenu pie is the same angle (2026-12-13), for
    // 3 to 12 items, opened from every slice of the first pie, summoned in the
    // middle and near each edge (where the pies may become fans), and a whole
    // pie's angles do not depend on where it was opened from. More than
    // eight items is never a pie (rule 2.21): a reel with controls, else a list.
    void submenuSlicesAreEven_data()
    {
        QTest::addColumn<int>("items");
        QTest::addColumn<bool>("controls");
        for (int n = 3; n <= 12; ++n) {
            QTest::addRow("%d items", n) << n << false;
            QTest::addRow("%d items, controls", n) << n << true;
        }
    }

    void submenuSlicesAreEven()
    {
        QFETCH(int, items);
        QFETCH(bool, controls);
        Menu menu;
        menu.root.id = "home";
        menu.root.label = "Home";
        menu.root.items = testmenus::leaves("", 8);
        for (MenuItem &m : menu.root.items) {
            m.action = {};
            m.items = testmenus::leaves(m.id + ".", items);
        }
        const std::vector<Point> at{{960, 540}, {408, 540}, {960, 1000}, {1700, 140}, {1880, 1040}};
        for (const Point p : at) {
            for (int opened = 0; opened < 8; ++opened) {
                PieStateMachine pie;
                pie.setControlsAvailable(controls);
                pie.summon(menu, p, screen, Mode::NodeChain, true, false);
                for (int k = 0; k <= opened; ++k) {
                    pie.step(1);
                }
                const std::size_t aimed = pie.aimed().value_or(99);
                pie.select();
                const QString where = QStringLiteral("%1 items from slice %2 at %3,%4").arg(items).arg(aimed).arg(p.x).arg(p.y);
                QVERIFY2(pie.levels().size() == 2, qPrintable(where));
                const PieGeometry &g = pie.levels().back().geometry;
                if (items > int(Metrics{}.maxSlices)) {
                    QVERIFY2(g.form == PieForm::List || g.form == PieForm::Reel, qPrintable(where));
                    continue;
                }
                QVERIFY2(g.form == PieForm::Full || g.form == PieForm::EdgeFan || g.form == PieForm::CornerFan, qPrintable(where));
                QCOMPARE(int(g.slices.size()), items);
                QVERIFY(!g.hasBack);
                const double span = g.form == PieForm::Full ? 360.0 : g.span;
                double total = 0;
                for (const SliceGeometry &s : g.slices) {
                    const double arc = s.to - s.from;
                    total += arc;
                    QVERIFY2(std::fabs(arc - span / items) < 1e-9, qPrintable(where + QStringLiteral(": a slice of %1 degrees, not %2").arg(arc).arg(span / items)));
                }
                QVERIFY2(std::fabs(total - span) < 1e-6, qPrintable(where));
                // No relationship to where it was opened from (the maintainer,
                // 2026-12-13: "Lets remove that relationship"): a whole pie
                // has the angles of any pie of that count, its first slice
                // straight up and the rest clockwise, whichever slice opened it.
                if (g.form == PieForm::Full) {
                    const PieGeometry plain = layoutLevel(std::size_t(items), {}, {960, 540}, screen, 1.0, 1, 0, Metrics{});
                    QCOMPARE(int(plain.form), int(PieForm::Full));
                    for (std::size_t k = 0; k < g.slices.size(); ++k) {
                        const SliceGeometry *mine = sliceFor(g, k);
                        const SliceGeometry *any = sliceFor(plain, k);
                        QVERIFY(mine && any);
                        QVERIFY2(std::fabs(std::remainder(mine->center - any->center, 360.0)) < 1e-9,
                                 qPrintable(where + QStringLiteral(": item %1 at %2 degrees, any pie has it at %3").arg(k).arg(mine->center).arg(any->center)));
                    }
                }
            }
        }
    }

    // Artbook plate hub-home: the hub of a pie that leads home is "aimed"
    // while the pointer is over it (the look reads "Home" there).
    void hubAimedWhereItLeadsHome()
    {
        const Point c{960, 540};
        PieStateMachine ctx;
        ctx.summon(testmenus::deep(4, 2), c, screen, Mode::NodeChain, false, false); // a context pie
        // Opened with the pointer in the hub (a fan from the Timepiece's band):
        // no "Home" until the pointer has left the hub once.
        ctx.pointerMoved({c.x + 5, c.y + 5});
        QVERIFY(!ctx.hubAimed());
        ctx.pointerMoved({c.x + 200, c.y});
        ctx.pointerMoved({c.x + 5, c.y + 5});
        QVERIFY(ctx.hubAimed());
        QVERIFY(!ctx.aimed());
        const PieGeometry g = ctx.levels().front().geometry;
        ctx.pointerMoved(pointAt(c, g.slices[1].center, g.radius - 10));
        QVERIFY(!ctx.hubAimed());
        QVERIFY(ctx.aimed().has_value());
        ctx.pointerMoved(c);
        QVERIFY(ctx.hubAimed());
        ctx.dismiss();
        QVERIFY(!ctx.hubAimed());

        // The home pie's hub leads nowhere at its top level, home inside it.
        PieStateMachine home;
        home.summon(testmenus::deep(4, 2), c, screen, Mode::NodeChain, true, false);
        home.pointerMoved(c);
        QVERIFY(!home.hubAimed());
        home.step(1);
        home.select();
        const Point sub = home.levels().back().geometry.center;
        home.pointerMoved(sub);
        QVERIFY(!home.hubAimed()); // a new level re-arms: the pointer hasn't left it yet
        home.pointerMoved({sub.x + 200, sub.y});
        home.pointerMoved(sub);
        QVERIFY(home.hubAimed());

        // A hollow ring: only the dot in the middle leads home.
        Anchor ring;
        ring.form = PieForm::Full;
        ring.hollow = true;
        ring.target = {900, 500, 64, 64};
        PieStateMachine hollow;
        hollow.summon(testmenus::flat(8), {932, 532}, screen, Mode::NodeChain, false, false, 1.0, ring);
        hollow.pointerMoved({932 + 300, 532}); // out once
        hollow.pointerMoved({932 + 30, 532});
        QVERIFY(!hollow.hubAimed());
        hollow.pointerMoved({932 + 2, 532});
        QVERIFY(hollow.hubAimed());
    }

    // Audit LW-14: a host that does not open home (no homeRequested
    // handler) says so; its hub then never reads "Home", and a click on it
    // does nothing. The home pie's own submenus still lead to its top.
    void hubOffersHomeOnlyWhereAvailable()
    {
        const Point c{960, 540};
        Recorder rec;
        PieStateMachine ctx({}, rec.callbacks());
        ctx.setHomeAvailable(false);
        ctx.summon(testmenus::deep(4, 2), c, screen, Mode::NodeChain, false, false);
        ctx.pointerMoved({c.x + 200, c.y});
        ctx.pointerMoved({c.x + 5, c.y + 5});
        QVERIFY(!ctx.hubAimed());
        ctx.pointerPressed({c.x + 5, c.y + 5});
        ctx.pointerReleased({c.x + 5, c.y + 5});
        QCOMPARE(rec.homeRequests, 0);
        QVERIFY(ctx.isOpen());
        ctx.home();
        QCOMPARE(rec.homeRequests, 0);
        // Turned on while the pointer rests in the hub: it reads Home at the next move.
        ctx.setHomeAvailable(true);
        ctx.pointerMoved({c.x + 6, c.y + 5});
        QVERIFY(ctx.hubAimed());
        ctx.setHomeAvailable(false);
        QVERIFY(!ctx.hubAimed()); // off at once
        // A home pie is not affected: inside a submenu its hub leads to the top.
        PieStateMachine home;
        home.setHomeAvailable(false);
        home.summon(testmenus::deep(4, 2), c, screen, Mode::NodeChain, true, false);
        home.step(1);
        home.select();
        const Point sub = home.levels().back().geometry.center;
        home.pointerMoved({sub.x + 200, sub.y});
        home.pointerMoved(sub);
        QVERIFY(home.hubAimed());
    }

    // The way back (the maintainer, 2026-12-04; plate hub-home): a home pie
    // opened from a context pie's hub leads back there from its own hub.
    void homeHubLeadsBackToItsContextPie()
    {
        const Point c{960, 540};
        int back = 0, home = 0, activated = 0;
        Callbacks cb;
        cb.backRequested = [&] { ++back; };
        cb.homeRequested = [&] { ++home; };
        cb.activated = [&](const std::vector<std::string> &, const MenuItem &) { ++activated; };
        PieStateMachine pie({}, cb);
        pie.setBackTarget("trip-photos.zip");
        pie.summon(testmenus::deep(4, 2), c, screen, Mode::NodeChain, true, false);
        QVERIFY(pie.hubLeadsBack());
        pie.pointerMoved({c.x + 200, c.y});
        pie.pointerMoved(c);
        QVERIFY(pie.hubAimed()); // lit: it leads somewhere now
        pie.pointerPressed(c);
        pie.pointerReleased(c);
        QCOMPARE(back, 1);
        QCOMPARE(home, 0);
        QCOMPARE(activated, 0);
        QVERIFY(pie.isOpen()); // the host replaces it
        pie.home(); // the keyboard's way (goHome)
        QCOMPARE(back, 2);
        // In a submenu the hub leads to the home pie's top, as before.
        pie.step(1);
        pie.select();
        QVERIFY(!pie.hubLeadsBack());
        pie.home();
        QCOMPARE(pie.levels().size(), 1u);
        QCOMPARE(back, 2);
        // Closing clears it: the next summon starts without it.
        pie.dismiss();
        QVERIFY(pie.backTarget().empty());
        pie.summon(testmenus::deep(4, 2), c, screen, Mode::NodeChain, true, false);
        QVERIFY(!pie.hubLeadsBack());
        pie.pointerMoved({c.x + 200, c.y});
        pie.pointerMoved(c);
        QVERIFY(!pie.hubAimed()); // the home pie's own hub again
        pie.home();
        QCOMPARE(back, 2);
    }

    // Child rings are a short arc outside the slice they came from (the
    // maintainer, 2026-12-04; plates p. 20 and desktop-1).
    void childRingsAreArcs()
    {
        const Point c{960, 540};
        PieStateMachine pie;
        pie.summon(testmenus::deep(6, 3), c, screen, Mode::ChildRing, false, false);
        const PieGeometry base = pie.levels().front().geometry;
        pie.step(1);
        pie.step(1); // slice 1, at 60 degrees
        pie.select();
        QCOMPARE(pie.levels().size(), 2u);
        const PieGeometry ring = pie.levels().back().geometry;
        QCOMPARE(ring.form, PieForm::Arc);
        QCOMPARE(ring.center.x, base.center.x); // around the same hub
        QCOMPARE(ring.innerRadius, base.radius + pie.metrics().childRingGap); // just outside the pie
        const double w = pie.metrics().childArcSliceAngle;
        QCOMPARE(ring.span, 6 * w);
        QVERIFY(std::fabs(std::remainder((ring.spanStart + ring.span / 2) - base.slices[1].center, 360.0)) < 1e-9); // centred on it
        for (std::size_t i = 0; i < 6; ++i) {
            QCOMPARE(ring.slices[i].to - ring.slices[i].from, w);
            if (i > 0) {
                QCOMPARE(ring.slices[i].from, ring.slices[i - 1].to); // in order, clockwise
            }
        }
        // Outside the arc, the nearer end slice (rule 1.12: every direction aims).
        pie.pointerMoved(pointAt(c, ring.spanStart - 40, ring.radius - 10));
        QCOMPARE(pie.aimed().value_or(99), 0u);
        pie.pointerMoved(pointAt(c, ring.spanStart + ring.span + 40, ring.radius - 10));
        QCOMPARE(pie.aimed().value_or(99), 5u);
        // A deeper ring is an arc outside the arc slice it came from.
        pie.pointerMoved(pointAt(c, ring.slices[2].center, ring.radius - 10));
        pie.select();
        QCOMPARE(pie.levels().size(), 3u);
        const PieGeometry &deeper = pie.levels().back().geometry;
        QCOMPARE(deeper.form, PieForm::Arc);
        QCOMPARE(deeper.innerRadius, ring.radius + pie.metrics().childRingGap);
        QVERIFY(std::fabs(std::remainder((deeper.spanStart + deeper.span / 2) - ring.slices[2].center, 360.0)) < 1e-9);

        // As many slices as a whole ring holds: it stays whole.
        Menu wide = testmenus::deep(2, 2);
        wide.root.items[0].items = testmenus::leaves("w", 15); // 15 x 24 = 360
        PieStateMachine whole;
        whole.setControlsAvailable(false); // no reel: more than eight stays a ring here
        whole.summon(wide, c, screen, Mode::ChildRing, false, false);
        whole.step(1);
        whole.select();
        QVERIFY(whole.levels().back().geometry.form != PieForm::Arc);
    }

    // Inside an edge fan, the arc stays within the fan's span.
    void childArcStaysInsideAFan()
    {
        PieStateMachine pie;
        pie.summon(testmenus::deep(4, 2), {960, 1060}, screen, Mode::ChildRing, false, false); // bottom edge
        const PieGeometry base = pie.levels().front().geometry;
        QCOMPARE(base.form, PieForm::EdgeFan);
        pie.step(1); // the first slice, at the fan's start
        pie.select();
        const PieGeometry &ring = pie.levels().back().geometry;
        QCOMPARE(ring.form, PieForm::Arc);
        const double rel = std::fmod(ring.spanStart - base.spanStart + 360.0, 360.0);
        QVERIFY2(rel <= base.span - ring.span + 1e-9 && rel >= -1e-9, "the arc starts inside the fan");
    }

    // The level too deep for a ring is a list beside the slice it came from,
    // not over the hub and the slices round it.
    void listBelowTheRingsIsBesideItsSlice()
    {
        for (const bool keep : {true, false}) {
            for (std::size_t first = 0; first < 6; ++first) {
                PieStateMachine pie;
                pie.setRingsKeepOnScreen(keep);
                pie.summon(testmenus::deep(6, 6), {960, 540}, screen, Mode::ChildRing, false, false);
                for (std::size_t i = 0; i <= first; ++i) {
                    pie.step(1);
                }
                pie.select();
                while (pie.levels().size() <= pie.metrics().maxPieDepth) {
                    pie.step(1);
                    const std::size_t before = pie.levels().size();
                    pie.select();
                    QCOMPARE(pie.levels().size(), before + 1);
                }
                const PieGeometry &list = pie.levels().back().geometry;
                QCOMPARE(list.form, PieForm::List);
                const PieGeometry &hub = pie.levels().front().geometry;
                const double right = list.center.x + list.width, bottom = list.center.y + list.rowHeight * 6;
                const double dx = std::max({list.center.x - hub.center.x, 0.0, hub.center.x - right});
                const double dy = std::max({list.center.y - hub.center.y, 0.0, hub.center.y - bottom});
                QCOMPARE(std::hypot(dx, dy) > hub.radius, keep); // false: as it always was
                QVERIFY(list.center.x >= 0 && list.center.y >= 0 && right <= screen.width && bottom <= screen.height);
            }
        }
    }

    // Near an edge, where no turn brings the arc on the screen, its slices get
    // narrower; with no room even then the level is a list beside its slice
    // (docs/decisions.md, 2026-12-31). Not for the keyboard's rings, which stay
    // as they were.
    void childRingsStayOnTheScreen()
    {
        const Rect handheld{0, 0, 1280, 800}; // and the same at a scale of 1.25
        const Rect scaled{0, 0, 1024, 640};
        int narrowed = 0, listed = 0, off = 0;
        for (const bool keep : {true, false}) {
            for (const Rect &on : {handheld, scaled}) {
                for (double x = 0; x <= on.width; x += on.width / 8) {
                    for (double y = 0; y <= on.height; y += on.height / 8) {
                        for (std::size_t first = 0; first < 6; ++first) {
                            PieStateMachine pie;
                            pie.setRingsKeepOnScreen(keep);
                            pie.summon(testmenus::deep(6, 4), {x, y}, on, Mode::ChildRing, false, false);
                            for (std::size_t i = 0; i <= first; ++i) {
                                pie.step(1);
                            }
                            pie.select();
                            for (int level = 0; level < 2; ++level) {
                                for (std::size_t i = 0; i < 3; ++i) {
                                    pie.step(1);
                                }
                                pie.select();
                            }
                            QCOMPARE(pie.levels().size(), 4u);
                            for (std::size_t i = 1; i < 4; ++i) {
                                const PieGeometry &g = pie.levels()[i].geometry;
                                QCOMPARE(g.slices.size(), 6u);
                                if (g.form == PieForm::List) {
                                    QVERIFY(keep);
                                    ++listed;
                                    QVERIFY(g.center.x >= -0.01 && g.center.y >= -0.01 && g.center.x + g.width <= on.width + 0.01);
                                    QVERIFY(g.center.y + g.rowHeight * 6 <= on.height + 0.01);
                                    continue;
                                }
                                QCOMPARE(g.form, PieForm::Arc);
                                narrowed += g.span < 6 * pie.metrics().childArcSliceAngle - 0.01;
                                QVERIFY(g.span >= 6 * pie.metrics().minChildArcSliceAngle - 0.01);
                                const double rim = g.radius + pie.metrics().rimOverhang;
                                for (double a = 0; a <= g.span; a += 1) {
                                    const Point p = pointAt(g.center, g.spanStart + a, rim);
                                    if (p.x < -0.5 || p.y < -0.5 || p.x > on.width + 0.5 || p.y > on.height + 0.5) {
                                        QVERIFY2(!keep, qPrintable(QStringLiteral("level %1 of a pie at %2, %3").arg(i).arg(x).arg(y)));
                                        ++off;
                                        break;
                                    }
                                }
                                // In order, and each aimed where it is drawn.
                                for (std::size_t k = 1; k < 6; ++k) {
                                    QVERIFY(std::fabs(g.slices[k].from - g.slices[k - 1].to) < 1e-6);
                                }
                                if (i == 3) {
                                    const auto &slice = g.slices[4];
                                    pie.pointerMoved(pointAt(g.center, slice.center, (g.innerRadius + g.radius) / 2));
                                    QCOMPARE(pie.aimed().value_or(99), 4u);
                                }
                            }
                        }
                    }
                }
            }
        }
        QVERIFY(narrowed > 0);
        QVERIFY(listed > 0);
        QVERIFY(off > 0); // the keyboard's, as before

        // With room nothing changes.
        PieStateMachine roomy, before;
        before.setRingsKeepOnScreen(false);
        for (PieStateMachine *pie : {&roomy, &before}) {
            pie->summon(testmenus::deep(6, 3), {960, 540}, screen, Mode::ChildRing, false, false);
            pie->step(1);
            pie->select();
            pie->step(1);
            pie->select();
        }
        for (std::size_t i = 1; i < 3; ++i) {
            QCOMPARE(roomy.levels()[i].geometry.spanStart, before.levels()[i].geometry.spanStart);
            QCOMPARE(roomy.levels()[i].geometry.span, before.levels()[i].geometry.span);
        }
    }

    void parentNodeClickReturnsToThatLevel()
    {
        PieStateMachine pie;
        pie.summon(testmenus::deep(8, 3), {700, 500}, screen, Mode::NodeChain, true);
        pie.step(1);
        pie.select();
        pie.step(1);
        pie.select();
        QCOMPARE(pie.levels().size(), 3u);
        const Point rootNode = pie.levels()[0].geometry.center;
        pie.pointerPressed(rootNode);
        pie.pointerReleased(rootNode);
        QCOMPARE(pie.levels().size(), 1u);
    }

    void dimmedSlicesTakeNoAimAndDoNothing()
    {
        Menu menu = testmenus::flat(4);
        menu.root.items[1].enabled = false;
        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        pie.summon(menu, {960, 540}, screen, Mode::ChildRing, false);
        pie.step(1);
        QCOMPARE(*pie.aimed(), 0u);
        pie.step(1);
        QCOMPARE(*pie.aimed(), 2u); // skips the dimmed slice
        const PieGeometry &g = pie.levels().back().geometry;
        const Point onDimmed = pointAt(g.center, g.slices[1].center, 100);
        pie.pointerMoved(onDimmed);
        QVERIFY(!pie.aimed().has_value());
        pie.pointerPressed(onDimmed);
        pie.pointerReleased(onDimmed);
        QVERIFY(pie.isOpen());
        QVERIFY(rec.activated.empty());
    }

    void quickSelectAndHubText()
    {
        Menu menu = testmenus::flat(3);
        menu.root.items[2].shortcut = "Ctrl+X";
        menu.root.items[2].description = "meta";
        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        pie.summon(menu, {960, 540}, screen, Mode::NodeChain, false);
        QCOMPARE(pie.hubLabel(), std::string("Flat")); // what it was summoned on (rule 1.3)
        pie.step(3);
        QCOMPARE(pie.hubLabel(), std::string("Item 2"));
        QCOMPARE(pie.hubDescription(), std::string("meta"));
        QVERIFY(!pie.quickSelect("Ctrl+Y"));
        QVERIFY(pie.quickSelect("Ctrl+X"));
        QCOMPARE(rec.activated.size(), 1u);
    }

    // A shortcut of a slice further in works from the first ring (rules 1.11,
    // 2.34; the maintainer, 2026-12-18), without opening anything on the way.
    void quickSelectReachesInside()
    {
        const auto leaf = [](const char *id, const char *shortcut) {
            MenuItem i;
            i.id = i.label = id;
            i.shortcut = shortcut;
            i.action.type = "t";
            return i;
        };
        Menu menu;
        menu.root.id = menu.root.label = "file";
        MenuItem edit, remove, view, more, off;
        edit.id = edit.label = "edit";
        edit.items = {leaf("cut", "Ctrl+X"), leaf("rename", "F2")};
        remove.id = remove.label = "remove";
        remove.items = {leaf("trash", "Del"), leaf("delete", "Shift+Del")};
        for (MenuItem &i : remove.items) {
            i.control.type = ControlType::Pull;
        }
        view.id = view.label = "view";
        view.items = {leaf("hidden", "Ctrl+H")};
        view.items[0].control.type = ControlType::Flip;
        off.id = off.label = "off";
        off.enabled = false;
        off.items = {leaf("gone", "Ctrl+G")};
        more.id = more.label = "more";
        more.items = {leaf("cut", "Ctrl+X"), leaf("zip", "Ctrl+Z")};
        more.items[1].enabled = false;
        menu.root.items = {edit, remove, view, off, more};
        Recorder rec;
        Callbacks callbacks = rec.callbacks();
        std::vector<std::vector<std::string>> toggled;
        callbacks.toggled = [&](const std::vector<std::string> &path, const MenuItem &, bool) {
            toggled.push_back(path);
        };
        PieStateMachine pie({}, callbacks);
        pie.setControlsAvailable(true);
        pie.summon(menu, {960, 540}, screen, Mode::NodeChain, false);
        // A switch flips and the pie stays, at the level it was.
        QVERIFY(pie.quickSelect("Ctrl+H"));
        QVERIFY(pie.isOpen() && pie.levels().size() == 1);
        QCOMPARE(toggled, (std::vector<std::vector<std::string>>{{"view", "hidden"}}));
        // What has to be pulled is only pointed at (rule 2.14).
        QVERIFY(pie.quickSelect("Del"));
        QVERIFY(pie.isOpen() && rec.activated.empty());
        QCOMPARE(pie.aimed().value_or(9), 1u);
        // Nothing dimmed, nor anything in a dimmed slice, nor one nobody has.
        QVERIFY(!pie.quickSelect("Ctrl+G") && !pie.quickSelect("Ctrl+Z") && !pie.quickSelect("F5"));
        // Run from where it is in its category, not from what More repeats.
        QVERIFY(pie.quickSelect("Ctrl+X"));
        QVERIFY(!pie.isOpen());
        QCOMPARE(rec.activated.size(), 1u);
        QCOMPARE(rec.activated.front(), (std::vector<std::string>{"edit", "cut"}));
    }

    void zoomKeepsDirections()
    {
        PieStateMachine pie;
        pie.summon(testmenus::flat(8), {960, 540}, screen, Mode::NodeChain, true);
        const double before = pie.levels()[0].geometry.radius;
        pie.zoomBy(2);
        QVERIFY(pie.levels()[0].geometry.radius > before);
        QCOMPARE(pie.levels()[0].geometry.slices[3].center, 135.0);
        pie.zoomBy(-100);
        QCOMPARE(pie.zoom(), pie.metrics().minZoom);
    }

    // A slice's description changes while the pie is open (a live value on
    // the status pie): the hub and the slice show it at once.
    // The commit distance is physical (decided 2026-12-01): the same
    // millimetres on every screen and at every zoom. Since the pie navigation
    // rule it only places submenus.
    void commitDistanceIsPhysical()
    {
        // A screen big enough that the submenu placed past the rim stays a
        // whole pie, its hub clear of the edge margin (LW-29).
        const Rect big{0, 0, 3840, 2160};
        for (const double pxPerMm : {96.0 / 25.4, 8.0}) {
            for (const double zoom : {1.0, 2.0}) {
                PieStateMachine pie;
                pie.setPixelsPerMillimetre(pxPerMm);
                pie.summon(testmenus::deep(4, 2), {1920, 1080}, big, Mode::NodeChain, false, true, zoom);
                const PieGeometry g = pie.levels().front().geometry;
                const double commit = pie.metrics().commitDistanceMm * pxPerMm;
                QCOMPARE(pie.metrics().commitDistancePx(), commit);
                // Older code that read the pixel field and scaled it by zoom
                // still strokes past the distance with its margin.
                QVERIFY(pie.metrics().commitDistance * pie.metrics().minZoom + 80 > pie.metrics().commitDistanceMm * 96.0 / 25.4);
                // It places a submenu opened by a key past the rim; it
                // commits nothing (pie navigation rule, 2026-12-01).
                pie.step(1);
                pie.select();
                QCOMPARE(pie.levels().size(), 2u);
                QVERIFY(std::fabs(distance(g.center, pie.levels().back().geometry.center) - (g.radius + commit)) < 1e-6);
            }
        }
        // Not a density: ignored.
        PieStateMachine pie;
        const double before = pie.metrics().pixelsPerMm;
        pie.setPixelsPerMillimetre(0);
        pie.setPixelsPerMillimetre(std::nan(""));
        QCOMPARE(pie.metrics().pixelsPerMm, before);
    }

    void setEnabledDimsLive()
    {
        PieStateMachine pie;
        Recorder rec;
        int changes = 0;
        Callbacks cb = rec.callbacks();
        cb.changed = [&] {
            ++changes;
        };
        pie.setCallbacks(cb);
        pie.summon(testmenus::deep(4, 2), {960, 540}, screen, Mode::NodeChain, false);
        pie.step(1);
        pie.step(1); // aim slice 1
        QCOMPARE(pie.aimed().value_or(99), 1u);
        changes = 0;
        QVERIFY(pie.setEnabled({"1"}, false));
        QCOMPARE(changes, 1);
        QVERIFY(!pie.aimed()); // it lost its aim
        QVERIFY(!pie.levels().back().geometry.slices[1].enabled);
        QVERIFY(pie.setEnabled({"1"}, false)); // no change
        QCOMPARE(changes, 1);
        // Pointing at it, stepping past it and its shortcut do nothing to it.
        const PieGeometry g = pie.levels().back().geometry;
        const Point onIt = pointAt(g.center, g.slices[1].center, (g.hubRadius + g.radius) / 2);
        pie.pointerMoved(onIt);
        QVERIFY(!pie.aimed());
        pie.pointerPressed(onIt);
        pie.pointerReleased(onIt);
        QCOMPARE(pie.levels().size(), 1u);
        pie.step(1); // from no aim: slice 0
        pie.step(1); // skips 1
        QCOMPARE(pie.aimed().value_or(99), 2u);
        // Undimmed: aimable and choosable again.
        QVERIFY(pie.setEnabled({"1"}, true));
        QVERIFY(pie.levels().back().geometry.slices[1].enabled);
        pie.pointerMoved(onIt);
        QCOMPARE(pie.aimed().value_or(99), 1u);
        // Nested items; unknown paths and the root change nothing.
        QVERIFY(pie.setEnabled({"0", "0.3"}, false));
        QVERIFY(!pie.levels().front().item->items[0].items[3].enabled);
        QVERIFY(!pie.setEnabled({}, false));
        QVERIFY(!pie.setEnabled({"nothing"}, false));
        QVERIFY(!pie.setEnabled({"0", "nothing"}, false));
        QVERIFY(rec.activated.empty());
    }

    void setDescriptionUpdatesLive()
    {
        PieStateMachine pie;
        int changes = 0;
        Callbacks cb;
        cb.changed = [&] {
            ++changes;
        };
        pie.setCallbacks(cb);
        pie.summon(testmenus::deep(4, 2), {960, 540}, screen, Mode::NodeChain, false);
        pie.step(1); // aim slice 0
        QCOMPARE(pie.hubLabel(), std::string("Item 0"));
        changes = 0;
        QVERIFY(pie.setDescription({"0"}, "56%"));
        QCOMPARE(pie.hubDescription(), std::string("56%"));
        QCOMPARE(pie.levels().back().item->items[0].description, std::string("56%"));
        QCOMPARE(changes, 1);
        QVERIFY(pie.setDescription({"0"}, "56%")); // the same text: no change
        QCOMPARE(changes, 1);
        // Nested, and the root (the hub's line at rest).
        QVERIFY(pie.setDescription({"1", "1.2"}, "Connected"));
        QCOMPARE(pie.levels().front().item->items[1].items[2].description, std::string("Connected"));
        QVERIFY(pie.setDescription({}, "4 on"));
        QCOMPARE(pie.levels().front().item->description, std::string("4 on"));
        // Unknown paths change nothing.
        QVERIFY(!pie.setDescription({"nothing"}, "x"));
        QVERIFY(!pie.setDescription({"0", "nothing"}, "x"));
        // Works on a closed pie's menu too (the next summon is a fresh copy).
        pie.dismiss();
        QVERIFY(pie.setDescription({"0"}, "57%"));
    }

    // A remembered zoom changed elsewhere applies to the open pie: size only,
    // clamped, and nothing while closed.
    void setZoomAppliesLive()
    {
        PieStateMachine pie;
        pie.setZoom(2.0);
        QCOMPARE(pie.zoom(), 1.0);
        pie.summon(testmenus::flat(8), {960, 540}, screen, Mode::NodeChain, true, false, 1.5);
        QCOMPARE(pie.zoom(), 1.5);
        pie.setZoom(2.0);
        QCOMPARE(pie.zoom(), 2.0);
        QCOMPARE(pie.levels()[0].geometry.radius, pie.metrics().radius * 2.0);
        QCOMPARE(pie.levels()[0].geometry.slices[3].center, 135.0);
        pie.setZoom(99);
        QCOMPARE(pie.zoom(), pie.metrics().maxZoom);
        pie.setZoom(qQNaN());
        QCOMPARE(pie.zoom(), pie.metrics().maxZoom);
    }

    // The clock's home fan (rule 4.2): a click opens it and it stays open,
    // while press, drag and release on a slice chooses it in one stroke. The
    // press on the clock is the summon itself (buttonHeld).
    void anchoredFanFromAHeldPress()
    {
        Anchor a;
        a.deadRadius = 30;
        const Point apex{960, 1040};
        {
            PieStateMachine pie;
            Recorder rec;
            pie.setCallbacks(rec.callbacks());
            pie.summon(testmenus::flat(8), apex, screen, Mode::NodeChain, true, true, 1.0, a);
            QVERIFY(pie.levels().front().geometry.hubless);
            pie.pointerReleased({apex.x + 3, apex.y - 3}); // released on the clock: a click
            QVERIFY(pie.isOpen());
            QVERIFY(rec.closed.empty());
        }
        {
            PieStateMachine pie;
            Recorder rec;
            pie.setCallbacks(rec.callbacks());
            pie.summon(testmenus::flat(8), apex, screen, Mode::NodeChain, true, true, 1.0, a);
            const SliceGeometry s = pie.levels().front().geometry.slices[3];
            for (int d = 40; d <= 300; d += 20) {
                pie.pointerMoved(pointAt(apex, s.center, d));
            }
            QCOMPARE(pie.aimed().value_or(99), 3u);
            pie.pointerReleased(pointAt(apex, s.center, 300));
            QVERIFY(!pie.isOpen());
            QCOMPARE(rec.activated.size(), 1u);
            QCOMPARE(rec.activated.front().back(), testmenus::flat(8).root.items[3].id);
        }
    }

    // Rule 2.32: in a hollow ring the opening is the content. A click on it
    // leaves the pie open; only the dot in the middle leads home; out to a
    // slice and back into the opening, then release, still cancels (rule 1.4).
    // A submenu opens where it was clicked (the maintainer, 2026-12-18), so
    // every slice of it is as near as any other. The parent's node makes room:
    // it stands clear of the new ring, on the side it came from, and a press on
    // it still goes back, to the parent where it was.
    void submenuOpensWhereItWasClicked()
    {
        for (const bool ring : {false, true}) { // a whole pie, and a hollow ring round a file's icon
            for (std::size_t slice = 0; slice < 8; ++slice) {
                PieStateMachine pie;
                Recorder rec;
                pie.setCallbacks(rec.callbacks());
                const Point c{960, 540};
                std::optional<Anchor> a;
                if (ring) {
                    a.emplace();
                    a->hollow = true;
                    a->hubless = true;
                    a->target = {900, 496, 120, 88};
                }
                pie.summon(testmenus::deep(8, 2), c, screen, Mode::NodeChain, false, false, 1.0, a);
                const PieGeometry root = pie.levels().front().geometry;
                const Point mid = pointAt(root.center, root.slices[slice].center, (root.hubRadius + root.radius) / 2);
                pie.pointerPressed(mid);
                pie.pointerReleased(mid);
                QCOMPARE(pie.levels().size(), 2u);
                const PieGeometry child = pie.levels().back().geometry;
                QVERIFY(distance(child.center, mid) < 0.01);
                const Point node = pie.nodePosition(0);
                const double size = pie.metrics().nodeRadius;
                QVERIFY(distance(child.center, node) >= child.radius + 2 * size - 0.01);
                QVERIFY(std::abs(std::remainder(angleOf(child.center, node) - angleOf(child.center, root.center), 360)) < 1);
                // Every point of the child's band toward the parent belongs to
                // a child slice, none to the parent node.
                for (double d = child.innerRadius + 1; d < child.radius; d += 5) {
                    pie.pointerMoved(pointAt(child.center, angleOf(child.center, node), d));
                    QVERIFY(pie.aimed().has_value());
                }
                // A click on the node goes back, to the parent where it was.
                pie.pointerPressed(node);
                pie.pointerReleased(node);
                QCOMPARE(pie.levels().size(), 1u);
                QVERIFY(distance(pie.levels().front().geometry.center, root.center) < 0.01);
            }
        }
    }

    // The second press of a double-click lands on the hub of the submenu the
    // first one opened. It is no click on the hub: home stays closed.
    void doubleClickOnASubmenuDoesNotLeadHome()
    {
        PieStateMachine pie;
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.setHomeAvailable(true);
        const Point c{960, 540};
        pie.summon(testmenus::deep(8, 2), c, screen, Mode::NodeChain, false, false);
        const Point mid = pointAt(c, 90, 100);
        for (int press = 0; press < 2; ++press) {
            pie.pointerPressed(mid);
            pie.pointerReleased(mid);
        }
        QCOMPARE(pie.levels().size(), 2u);
        QCOMPARE(rec.homeRequests, 0);
        // Out of the hub and back: now it is the hub that is clicked.
        pie.pointerMoved(pointAt(mid, 0, 100));
        pie.pointerMoved(mid);
        pie.pointerPressed(mid);
        pie.pointerReleased(mid);
        QCOMPARE(rec.homeRequests, 1);
    }

    // Deep in a chain, also where it folds back on itself or runs along an
    // edge: every node is on the screen, off the newest ring and off the others.
    void everyNodeKeepsClear()
    {
        for (const Point c : {Point{960, 540}, Point{200, 200}, Point{1700, 900}}) {
            for (const int first : {0, 1, 4, 6}) {
                for (const int second : {0, 2, 3, 4}) {
                    PieStateMachine pie;
                    Recorder rec;
                    pie.setCallbacks(rec.callbacks());
                    pie.summon(testmenus::deep(8, 4), c, screen, Mode::NodeChain, false, false);
                    for (const int slice : {first, second, first}) {
                        const PieGeometry &g = pie.levels().back().geometry;
                        const Point p = pointAt(g.center, sliceFor(g, std::size_t(slice))->center, (g.hubRadius + g.radius) / 2);
                        pie.pointerPressed(p);
                        pie.pointerReleased(p);
                    }
                    const std::size_t n = pie.levels().size();
                    QCOMPARE(n, 4u);
                    const PieGeometry &front = pie.levels().back().geometry;
                    const double node = pie.metrics().nodeRadius;
                    const QString where = QStringLiteral("at %1,%2: %3 then %4").arg(c.x).arg(c.y).arg(first).arg(second);
                    for (std::size_t i = 0; i + 1 < n; ++i) {
                        const Point p = pie.nodePosition(i);
                        QVERIFY2(p.x >= 0 && p.y >= 0 && p.x <= screen.width && p.y <= screen.height, qPrintable(where));
                        QVERIFY2(distance(p, front.center) >= front.radius + node - 0.01, qPrintable(where));
                        for (std::size_t j = 0; j < i; ++j) {
                            QVERIFY2(distance(p, pie.nodePosition(j)) >= 2 * node - 0.01, qPrintable(where));
                        }
                    }
                }
            }
        }
    }

    // PE-01 (audit 2026-12-06; the audit's input was 1760,540, moved in so
    // the root stays a whole pie with the rim overhang of LW-29): against a
    // screen edge the layout pulls a
    // submenu back over its parent's node. The newest level wins there: a
    // click on its slice over the node chooses in it, never goes back.
    void submenuAtAnEdgeTakesItsClicksOverTheNode()
    {
        PieStateMachine pie;
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.summon(testmenus::deep(4, 2), {1740, 540}, screen, Mode::NodeChain, false, false);
        QCOMPARE(pie.levels().front().geometry.form, PieForm::Full);
        pie.pointerPressed({1830, 540}); // slice 1 (90°), mid-band
        pie.pointerReleased({1830, 540});
        QCOMPARE(pie.levels().size(), 2u);
        const PieGeometry &child = pie.levels().back().geometry;
        const Point parent = pie.levels().front().geometry.center;
        QVERIFY(distance(child.center, parent) < child.radius); // a fan at the edge, over the parent
        QVERIFY(distance(child.center, pie.nodePosition(0)) >= child.radius + pie.metrics().nodeRadius); // its node made room
        pie.pointerMoved({1775, 540});
        QVERIFY(pie.aimed().has_value());
        pie.pointerPressed({1775, 540});
        pie.pointerReleased({1775, 540});
        QCOMPARE(rec.activated.size(), 1u);
        QCOMPARE(rec.activated.front().front(), std::string("1"));
    }

    // PE-01: zooming in after a click-open keeps the parent's node clear of
    // the submenu where the screen has room, and the newest level wins
    // where it has not.
    void zoomKeepsTheParentNodeClear()
    {
        PieStateMachine pie;
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        const Point c{960, 540};
        pie.summon(testmenus::deep(8, 2), c, screen, Mode::NodeChain, false, false);
        const SliceGeometry s = pie.levels().front().geometry.slices[2]; // right
        const Point mid = pointAt(c, s.center, 100);
        pie.pointerPressed(mid);
        pie.pointerReleased(mid);
        QCOMPARE(pie.levels().size(), 2u);
        for (int notch = 0; notch < 12; ++notch) {
            pie.zoomBy(1);
            const PieGeometry &parent = pie.levels().front().geometry;
            const PieGeometry &child = pie.levels().back().geometry;
            const double clear = (pie.metrics().radius + 2 * pie.metrics().nodeRadius) * pie.zoom();
            if (child.form == PieForm::Full) {
                QVERIFY2(distance(child.center, pie.nodePosition(0)) >= clear - 0.01, qPrintable(QString::number(pie.zoom())));
            }
            // Every point of the child's band toward the parent aims a child slice.
            const double back = angleOf(child.center, parent.center);
            for (double d = child.hubRadius + 1; d < child.radius; d += 5) {
                const Point p = pointAt(child.center, back, d);
                if (p.x < 0 || p.x > screen.width || p.y < 0 || p.y > screen.height) {
                    break;
                }
                pie.pointerMoved(p);
                QVERIFY2(pie.aimed().has_value(), qPrintable(QStringLiteral("zoom %1 d %2").arg(pie.zoom()).arg(d)));
            }
        }
        const PieGeometry &child = pie.levels().back().geometry;
        const Point node = pie.nodePosition(0);
        if (distance(child.center, node) < child.radius) {
            pie.pointerPressed(node);
            pie.pointerReleased(node);
            QCOMPARE(rec.activated.size(), 1u); // chose in the child, did not go back
        }
    }

    // PE-02: a list deep in a node chain may be drawn across an earlier
    // node; a click on any of its rows chooses that row.
    void listOverANodeChoosesItsRows()
    {
        bool overlapped = false;
        for (int row = 0; row < 8; ++row) {
            PieStateMachine pie;
            Recorder rec;
            pie.setCallbacks(rec.callbacks());
            pie.summon(testmenus::deep(8, 5), {700, 400}, screen, Mode::NodeChain, false, false);
            // Right, left, right, left: the chain folds back on itself.
            for (const int slice : {2, 6, 2, 6}) {
                const PieGeometry &g = pie.levels().back().geometry;
                const Point p = pointAt(g.center, sliceFor(g, std::size_t(slice))->center, (g.hubRadius + g.radius) / 2);
                pie.pointerPressed(p);
                pie.pointerReleased(p);
            }
            QCOMPARE(pie.levels().size(), 5u);
            const PieGeometry &list = pie.levels().back().geometry;
            QCOMPARE(list.form, PieForm::List);
            for (std::size_t i = 0; i + 1 < pie.levels().size(); ++i) {
                const Point n = pie.levels()[i].geometry.center;
                const double dx = n.x - list.center.x, dy = n.y - list.center.y;
                overlapped = overlapped || (dx >= -pie.metrics().nodeRadius && dx <= list.width + pie.metrics().nodeRadius && dy >= -pie.metrics().nodeRadius && dy <= list.rowHeight * 8 + pie.metrics().nodeRadius);
            }
            const Point at{list.center.x + list.width / 2, list.center.y + list.rowHeight * (row + 0.5)};
            pie.pointerPressed(at);
            pie.pointerReleased(at);
            QCOMPARE(rec.activated.size(), 1u);
            QCOMPARE(rec.activated.front().back(), "2.6.2.6." + std::to_string(row));
        }
        QVERIFY(overlapped); // the case this guards is really there
    }

    // PE-03 (audit 2026-12-06): with no controls to draw a reel, a submenu
    // of more than eight in child rings is a plain list beside its slice,
    // never an arc of radius 0 hit by angle.
    void childRingLongSubmenuWithoutControlsIsAList()
    {
        Menu m = testmenus::deep(8, 2);
        m.root.items[0].items = testmenus::leaves("x", 9);
        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        pie.summon(m, {960, 540}, screen, Mode::ChildRing, false, false);
        pie.step(1);
        pie.select();
        QCOMPARE(pie.levels().size(), 2u);
        const PieGeometry &list = pie.levels().back().geometry;
        QCOMPARE(list.form, PieForm::List);
        QCOMPARE(list.slices.size(), 9u);
        const PieGeometry &root = pie.levels().front().geometry;
        // Beside the pie: no corner of the list inside the root's rim.
        for (const Point corner : {list.center, Point{list.center.x + list.width, list.center.y},
                                   Point{list.center.x, list.center.y + list.rowHeight * 9}, Point{list.center.x + list.width, list.center.y + list.rowHeight * 9}}) {
            QVERIFY(distance(root.center, corner) >= root.radius - 0.01);
        }
        // Every row is its own target.
        for (std::size_t row = 0; row < 9; ++row) {
            pie.pointerMoved({list.center.x + list.width / 2, list.center.y + list.rowHeight * (double(row) + 0.5)});
            QCOMPARE(pie.aimed().value_or(99), row);
        }
        pie.step(1);
        QVERIFY(pie.aimed().has_value());
        // A mode change keeps it a list.
        pie.setMode(Mode::NodeChain);
        pie.setMode(Mode::ChildRing);
        QCOMPARE(pie.levels().back().geometry.form, PieForm::List);
    }

    // Below the third level, child rings give way to lists; a list's submenu
    // opens beside its row, never on top of the list it came from.
    void childRingListSubmenuBesideItsRow()
    {
        PieStateMachine pie;
        pie.summon(testmenus::deep(8, 6), {960, 540}, screen, Mode::ChildRing, false, false);
        while (pie.levels().size() < 6) {
            pie.step(1);
            pie.select();
        }
        QCOMPARE(pie.levels()[3].geometry.form, PieForm::Arc); // the third submenu level: still a (child-ring) arc
        const PieGeometry &list = pie.levels()[4].geometry;
        const PieGeometry &sub = pie.levels()[5].geometry;
        QCOMPARE(list.form, PieForm::List);
        QCOMPARE(sub.form, PieForm::List);
        QCOMPARE(sub.center.x, list.center.x + list.width);
        QCOMPARE(sub.center.y, list.center.y);
    }

    void hollowRingOpening()
    {
        Anchor a;
        a.form = PieForm::Full;
        a.hollow = true;
        a.target = {900, 500, 64, 64};
        const Point c{932, 532};
        {
            PieStateMachine pie;
            Recorder rec;
            pie.setCallbacks(rec.callbacks());
            pie.summon(testmenus::flat(8), c, screen, Mode::NodeChain, false, false, 1.0, a);
            QVERIFY(pie.levels().front().geometry.hollow);
            pie.pointerPressed({c.x + 30, c.y + 20});
            pie.pointerReleased({c.x + 30, c.y + 20});
            QVERIFY(pie.isOpen());
            QCOMPARE(rec.homeRequests, 0);
            pie.pointerPressed({c.x + 2, c.y - 2});
            pie.pointerReleased({c.x + 2, c.y - 2});
            QCOMPARE(rec.homeRequests, 1);
        }
        {
            PieStateMachine pie;
            Recorder rec;
            pie.setCallbacks(rec.callbacks());
            pie.summon(testmenus::flat(8), c, screen, Mode::NodeChain, false, true, 1.0, a);
            const SliceGeometry s = pie.levels().front().geometry.slices[2];
            pie.pointerMoved(pointAt(c, s.center, 200));
            QCOMPARE(pie.aimed().value_or(99), 2u);
            pie.pointerMoved({c.x + 20, c.y});
            QVERIFY(!pie.aimed());
            pie.pointerReleased({c.x + 20, c.y});
            QVERIFY(!pie.isOpen());
            QVERIFY(rec.activated.empty());
        }
    }
    // The List form (rule 2.41): every level a list, placed as a classic menu.
    void listFormSummon()
    {
        for (const Mode mode : {Mode::NodeChain, Mode::ChildRing}) {
            PieStateMachine pie;
            Recorder rec;
            pie.setCallbacks(rec.callbacks());
            const Point at{400, 300};
            // A held summon press (Shift+right-click) released where it began
            // chooses nothing: the list opens just past the pointer.
            pie.summon(testmenus::deep(8, 4), at, screen, mode, false, true, 1.0, std::nullopt, SummonForm::List);
            QCOMPARE(pie.summonForm(), SummonForm::List);
            const PieGeometry &root = pie.levels().front().geometry;
            QCOMPARE(root.form, PieForm::List);
            QVERIFY(root.center.x > at.x && root.center.y > at.y);
            pie.pointerReleased(at);
            QVERIFY(pie.isOpen());
            QVERIFY(rec.activated.empty());

            // Every level a list, down past the pie depth; each opens beside its row.
            for (std::size_t level = 0; level < 3; ++level) {
                const PieGeometry parent = pie.levels().back().geometry;
                pie.step(1);
                pie.step(1); // row 1
                pie.select();
                QCOMPARE(pie.levels().size(), level + 2);
                const PieGeometry &g = pie.levels().back().geometry;
                QCOMPARE(g.form, PieForm::List);
                QCOMPARE(g.center.x, parent.center.x + parent.width);
                QCOMPARE(g.center.y, parent.center.y + rowTop(parent, 1)); // past the root's header too
            }
            // A click on a row chooses it.
            const PieGeometry &last = pie.levels().back().geometry;
            const Point row2{last.center.x + 10, last.center.y + rowTop(last, 2) + last.rowHeight / 2};
            pie.pointerPressed(row2);
            pie.pointerReleased(row2);
            QCOMPARE(rec.activated.size(), 1u);
            // Row 1 on three levels, then row 2: ids "1", "1.1", ... (built
            // here, since a dotted four-part id reads as an address to the PII scan).
            const std::vector<std::string> &path = rec.activated.front();
            QCOMPARE(path.size(), 4u);
            QCOMPARE(path[0], std::string("1"));
            for (std::size_t k = 1; k < path.size(); ++k) {
                QCOMPARE(path[k], path[k - 1] + (k < 3 ? ".1" : ".2"));
            }
        }
    }

    // Rule 2.42 (plate p. 60): the themed list's first level has a header
    // naming the target; separators are short rows of their own. Neither
    // aims anything, and rows and submenus sit past them.
    void listHeaderAndSeparators()
    {
        Menu m = testmenus::flat(5);
        m.root.items[2].separator = true;
        m.root.items[3].section = "View";
        m.root.items[0].separator = true; // before the first row: no separator row
        m.root.items[4].items = testmenus::leaves("sub", 3);
        m.root.items[4].action = {};
        m.root.items[4].items[1].separator = true;
        for (const double zoom : {1.0, 2.0}) {
            Recorder rec;
            PieStateMachine pie({}, rec.callbacks());
            const Point at{300, 200};
            pie.summon(m, at, screen, Mode::NodeChain, false, false, zoom, std::nullopt, SummonForm::List);
            const PieGeometry &g = pie.levels().front().geometry;
            const Metrics &mt = pie.metrics();
            QCOMPARE(g.form, PieForm::List);
            QCOMPARE(g.center.y, at.y + 1); // the header is below the pointer too
            QCOMPARE(g.headerHeight, mt.listHeaderHeight * zoom);
            const double sep = mt.listSeparatorHeight * zoom;
            const std::vector<double> tops{g.headerHeight, g.headerHeight + g.rowHeight, g.headerHeight + 2 * g.rowHeight + sep,
                                           g.headerHeight + 3 * g.rowHeight + 2 * sep, g.headerHeight + 4 * g.rowHeight + 2 * sep};
            for (std::size_t row = 0; row < tops.size(); ++row) {
                QCOMPARE(rowTop(g, row), tops[row]);
                const Hit hit = hitTest(g, {g.center.x + 10, g.center.y + tops[row] + g.rowHeight / 2});
                QVERIFY(hit.kind == Hit::Kind::Slice);
                QCOMPARE(hit.slice, row);
            }
            QCOMPARE(listHeight(g), tops.back() + g.rowHeight);
            // The header and a separator row aim nothing.
            QVERIFY(hitTest(g, {g.center.x + 10, g.center.y + g.headerHeight / 2}).kind == Hit::Kind::None);
            QVERIFY(hitTest(g, {g.center.x + 10, g.center.y + tops[2] - sep / 2}).kind == Hit::Kind::None);
            pie.pointerMoved({g.center.x + 10, g.center.y + g.headerHeight / 2});
            QVERIFY(!pie.aimed());
            // A submenu opens beside its own row; it has no header, and its
            // separator gets its row.
            pie.pointerMoved({g.center.x + 10, g.center.y + tops[4] + g.rowHeight / 2});
            pie.select();
            QCOMPARE(pie.levels().size(), 2u);
            const PieGeometry &sub = pie.levels().back().geometry;
            QCOMPARE(sub.center.y, g.center.y + tops[4]);
            QCOMPARE(sub.headerHeight, 0.0);
            QCOMPARE(rowTop(sub, 1), sub.rowHeight + sep);
            // A click on the row after the separator chooses it.
            const Point second{sub.center.x + 10, sub.center.y + rowTop(sub, 1) + sub.rowHeight / 2};
            pie.pointerPressed(second);
            pie.pointerReleased(second);
            QCOMPARE(rec.activated.size(), 1u);
            QCOMPARE(rec.activated.front().back(), std::string("sub1"));
        }
        // A pie (not the List form) has no header, and its lists (more than
        // eight) still get separator rows.
        {
            Menu longMenu = testmenus::flat(10);
            longMenu.root.items[5].separator = true;
            PieStateMachine pie;
            pie.summon(longMenu, {300, 200}, screen, Mode::NodeChain, false, false);
            const PieGeometry &g = pie.levels().front().geometry;
            QCOMPARE(g.form, PieForm::List);
            QCOMPARE(g.headerHeight, 0.0);
            QCOMPARE(rowTop(g, 5), 5 * g.rowHeight + pie.metrics().listSeparatorHeight);
        }
        // A root with no label gets no header; near the bottom the whole
        // plate, header included, stays on screen.
        {
            Menu unnamed = testmenus::flat(4);
            unnamed.root.label.clear();
            PieStateMachine pie;
            pie.summon(unnamed, {300, 200}, screen, Mode::NodeChain, false, false, 1.0, std::nullopt, SummonForm::List);
            QCOMPARE(pie.levels().front().geometry.headerHeight, 0.0);
            PieStateMachine low;
            low.summon(m, {300, screen.height - 5}, screen, Mode::NodeChain, false, false, 1.0, std::nullopt, SummonForm::List);
            const PieGeometry &g = low.levels().front().geometry;
            QCOMPARE(g.center.y + listHeight(g), screen.y + screen.height);
        }
    }

    void listFormEdgesAndLongMenus()
    {
        // Near the right and bottom edges the list opens left of the pointer,
        // moved up only as far as the bottom needs, still clear of it; a
        // submenu with no room on the right opens on its parent's left.
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        const Point at{1900, 1070};
        pie.summon(testmenus::deep(8, 2), at, screen, Mode::NodeChain, false, true, 1.0, std::nullopt, SummonForm::List);
        const PieGeometry root = pie.levels().front().geometry;
        QCOMPARE(root.center.x + root.width, at.x - 1);
        QCOMPARE(root.center.y + listHeight(root), screen.height); // flush with the bottom, not flipped above
        pie.step(1);
        pie.select();
        const PieGeometry &sub = pie.levels().back().geometry;
        QCOMPARE(sub.form, PieForm::List);
        QCOMPARE(sub.center.x + sub.width, root.center.x);

        // Dolphin's empty-folder list (the integration's live check, 1b): a
        // click at y 500 on a 768 px screen, a list too tall for the room
        // below. It moves up just enough, so its top is as near the pointer
        // as it can be; the pointer stays outside it, on its left.
        {
            const Rect laptop{0, 0, 1366, 768};
            const Point click{700, 500};
            PieStateMachine dolphin;
            dolphin.summon(testmenus::flat(13), click, laptop, Mode::NodeChain, false, true, 1.0, std::nullopt, SummonForm::List);
            const PieGeometry &g = dolphin.levels().front().geometry;
            QCOMPARE(g.form, PieForm::List);
            const double height = listHeight(g);
            QVERIFY(click.y + height > laptop.height); // it does not fit below
            QCOMPARE(g.center.y + height, laptop.height); // moved up only as far as needed
            QVERIFY(g.center.y > click.y - height); // not flipped whole above the pointer
            QCOMPARE(g.center.x, click.x + 1); // just right of the pointer
            QVERIFY(hitTest(g, click).kind == Hit::Kind::None); // the pointer starts outside
            dolphin.pointerReleased(click); // the held summon's release chooses nothing
            QVERIFY(dolphin.isOpen());
            // Room below: just past the pointer, as before.
            PieStateMachine roomy;
            roomy.summon(testmenus::flat(3), click, laptop, Mode::NodeChain, false, false, 1.0, std::nullopt, SummonForm::List);
            QCOMPARE(roomy.levels().front().geometry.center.y, click.y + 1);
        }

        // More than eight items stay a list (no A to Z reel), even with controls.
        PieStateMachine longMenu;
        longMenu.setControlsAvailable(true);
        longMenu.summon(testmenus::flat(20), {100, 100}, screen, Mode::NodeChain, false, false, 1.0, std::nullopt, SummonForm::List);
        QVERIFY(!longMenu.controlActive());
        QCOMPARE(longMenu.levels().front().geometry.form, PieForm::List);
        QCOMPARE(longMenu.levels().front().geometry.slices.size(), 20u);

        // An anchor is ignored: a list opens beside the point. Zoom scales it.
        Anchor a;
        a.form = PieForm::EdgeFan;
        PieStateMachine anchored;
        anchored.summon(testmenus::flat(4), {500, 500}, screen, Mode::NodeChain, false, false, 2.0, a, SummonForm::List);
        const PieGeometry &g = anchored.levels().front().geometry;
        QCOMPARE(g.form, PieForm::List);
        QCOMPARE(g.width, anchored.metrics().listWidth * 2);
        // The usual form again on the next summon.
        anchored.summon(testmenus::flat(4), {500, 500}, screen, Mode::NodeChain, false, false);
        QCOMPARE(anchored.summonForm(), SummonForm::Auto);
        QCOMPARE(anchored.levels().front().geometry.form, PieForm::Full);
    }

    // Rule 2.41 everywhere (the maintainer, 2026-12-10): a Shift+right-click
    // opens any pie as its classic list; a plain right-click opens the pie;
    // an explicit form wins over the trigger either way.
    void shiftRightClickOpensTheList()
    {
        const SummonTrigger shiftRight{true, true}, right{true, false}, shiftLeft{false, true}, none{};
        static_assert(summonFormFor(SummonForm::Auto, SummonTrigger{true, true}) == SummonForm::List);
        QCOMPARE(summonFormFor(SummonForm::Auto, shiftRight), SummonForm::List);
        QCOMPARE(summonFormFor(SummonForm::Auto, right), SummonForm::Auto);
        QCOMPARE(summonFormFor(SummonForm::Auto, shiftLeft), SummonForm::Auto); // Shift alone is not the context click
        QCOMPARE(summonFormFor(SummonForm::Auto, none), SummonForm::Auto);
        QCOMPARE(summonFormFor(SummonForm::Pie, shiftRight), SummonForm::Pie); // explicit pie
        QCOMPARE(summonFormFor(SummonForm::List, none), SummonForm::List); // explicit list

        // Pie lays out as Auto does: same forms, same anchor.
        Anchor a;
        a.form = PieForm::EdgeFan;
        for (const SummonForm f : {SummonForm::Auto, SummonForm::Pie}) {
            PieStateMachine pie;
            pie.summon(testmenus::deep(5, 2), {960, 540}, screen, Mode::NodeChain, false, false, 1.0, std::nullopt, f);
            QCOMPARE(pie.levels().front().geometry.form, PieForm::Full);
            pie.step(1);
            pie.select();
            QCOMPARE(pie.levels().back().geometry.form, PieForm::Full);
            PieStateMachine fan;
            fan.summon(testmenus::flat(4), {960, 1040}, screen, Mode::NodeChain, false, false, 1.0, a, f);
            QCOMPARE(fan.levels().front().geometry.form, PieForm::EdgeFan);
        }
        // The list keeps the items, their order, submenus and states.
        Menu m = testmenus::deep(5, 2);
        m.root.items[1].enabled = false;
        m.root.items[3].control.type = ControlType::Flip;
        m.root.items[3].items.clear();
        m.root.items[3].checked = true;
        PieStateMachine list;
        list.summon(m, {960, 540}, screen, Mode::NodeChain, false, false, 1.0, a, summonFormFor(SummonForm::Auto, shiftRight));
        const PieGeometry &g = list.levels().front().geometry;
        QCOMPARE(g.form, PieForm::List);
        QCOMPARE(g.slices.size(), 5u);
        for (std::size_t i = 0; i < 5; ++i) {
            QCOMPARE(g.slices[i].index, i);
        }
        QVERIFY(!g.slices[1].enabled);
        QVERIFY(list.levels().front().item->items[3].checked);
        list.step(1);
        list.select(); // the first row's submenu opens as a list
        QCOMPARE(list.levels().size(), 2u);
        QCOMPARE(list.levels().back().geometry.form, PieForm::List);
        list.back(); // Esc: back a level, then closed
        QCOMPARE(list.levels().size(), 1u);
        list.back();
        QVERIFY(!list.isOpen());
    }
};

QTEST_GUILESS_MAIN(StateMachineTest)
#include "statemachine_test.moc"
