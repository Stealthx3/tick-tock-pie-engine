// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What a host changes or finishes while its pie is open: one slice replaced in
// place (setItem()), an action that leaves the pie open (Action::stays), and a
// control type from a newer engine (docs/menu-model.md).

#include "menuformat.h"
#include "statemachine.h"
#include "testmenus.h"

#include <QTest>

#include <cmath>
#include <limits>

using namespace ticktock::pieengine;

namespace
{
const Rect screen{0, 0, 1920, 1080};
const Point centre{960, 540};
using Path = std::vector<std::string>;

MenuItem item(const char *json)
{
    const MenuItemReadResult r = readMenuItem(json);
    Q_ASSERT_X(r.item, "item", r.errors.empty() ? "" : r.errors.front().c_str());
    return *r.item;
}

/// The home pie's Music slice in its three states, with neighbours.
const char *const playing = R"({"id":"music","label":"Music","shortcut":"Meta+M","control":{"type":"music"}})";
const char *const starts = R"({"id":"music","label":"Music","shortcut":"Meta+M","description":"Open Elisa","action":{"type":"music.open","stays":true}})";
const char *const nothing = R"({"id":"music","label":"Music","shortcut":"Meta+M","description":"No music app installed","enabled":false})";

struct Pie {
    std::vector<Path> activated;
    std::vector<CloseReason> closed;
    int changes = 0;
    int replaced = 0;
    std::function<void()> whenActivated;
    PieStateMachine pie;

    explicit Pie(const char *music = starts, bool controls = true)
    {
        Callbacks cb;
        cb.activated = [this](const Path &path, const MenuItem &) {
            activated.push_back(path);
            if (whenActivated) {
                whenActivated();
            }
        };
        cb.closed = [this](CloseReason r) {
            closed.push_back(r);
        };
        cb.changed = [this] {
            ++changes;
        };
        cb.itemReplaced = [this] {
            ++replaced;
        };
        pie.setCallbacks(cb);
        pie.setControlsAvailable(controls);
        open(music);
    }
    void open(const char *music = starts, bool held = false)
    {
        Menu menu = testmenus::flat(4);
        menu.root.items[1] = item(music);
        menu.root.items[2] = item(R"({"id":"apps","label":"Apps","items":[{"id":"a","label":"A","action":{"type":"run"}},{"id":"b","label":"B","action":{"type":"run"}}]})");
        menu.root.items.push_back(item(R"({"id":"off","label":"Power off","control":{"type":"pull"},"action":{"type":"off"}})"));
        pie.summon(menu, centre, screen, Mode::NodeChain, true, held, 1.2);
    }
    Point at(std::size_t slice) const
    {
        const PieGeometry &g = pie.levels().back().geometry;
        return pointAt(g.center, g.slices[slice].center, g.radius - 10);
    }
    void click(std::size_t slice)
    {
        pie.pointerMoved(at(slice));
        pie.pointerPressed(at(slice));
        pie.pointerReleased(at(slice));
    }
    const MenuItem &slice(std::size_t i) const
    {
        return pie.levels().back().item->items[i];
    }
};
}

class LiveItemsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // ---- The music control, and types not known ----

    void theMusicControl()
    {
        QCOMPARE(controlTypeFromName("music"), std::optional(ControlType::Music));
        QCOMPARE(controlTypeName(ControlType::Music), std::string("music"));
        // The Timepiece's Calendar (the maintainer, 2026-12-22): known, in the
        // pie's place, with no items and no action.
        QCOMPARE(controlTypeFromName("calendar"), std::optional(ControlType::Calendar));
        QCOMPARE(controlTypeName(ControlType::Calendar), std::string("calendar"));
        QVERIFY(readMenuItem(R"({"id":"c","label":"Calendar","control":{"type":"calendar"}})").item);
        QVERIFY(!readMenuItem(R"({"id":"c","label":"Calendar","control":{"type":"calendar"},"action":{"type":"x"}})").item);
        {
            Pie c(R"({"id":"cal","label":"Calendar","control":{"type":"calendar"}})");
            c.click(1);
            QVERIFY(c.pie.controlActive());
            QCOMPARE(c.pie.levels().back().geometry.form, PieForm::Control);
            QVERIFY(c.activated.empty());
            Pie none(R"({"id":"cal","label":"Calendar","control":{"type":"calendar"}})", false);
            none.click(1);
            QVERIFY(!none.pie.controlActive()); // nobody to draw it: dimmed
        }
        Pie p(playing);
        p.click(1);
        QVERIFY(p.pie.controlActive());
        QCOMPARE(p.pie.levels().back().geometry.form, PieForm::Control);
        QVERIFY(p.activated.empty());
        p.pie.back();
        QVERIFY(!p.pie.controlActive() && p.pie.aimed() == 1u);
        // Nobody to draw it: dimmed.
        Pie none(playing, false);
        none.click(1);
        QVERIFY(!none.pie.controlActive() && none.pie.isOpen());
        QVERIFY(!none.pie.levels().back().geometry.slices[1].enabled);
        // It needs no binding, and has no action or items of its own.
        QVERIFY(readMenuItem(playing).errors.empty());
        QVERIFY(!readMenuItem(R"({"id":"m","label":"M","control":{"type":"music"},"action":{"type":"x"}})").item);
        QVERIFY(!readMenuItem(R"({"id":"m","label":"M","control":{"type":"music"},"items":[{"id":"a","label":"A"}]})").item);
    }

    void aControlTypeFromANewerEngine()
    {
        const char *const doc = R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"m","label":"M","items":[
            {"id":"a","label":"A","action":{"type":"run"}},
            {"id":"knob","label":"Knob","control":{"type":"knob","binding":"x","args":{"k":"v"}},"action":{"type":"danger"},"checked":true},
            {"id":"b","label":"B","action":{"type":"run"}}]}})";
        const MenuReadResult r = readMenu(doc);
        QVERIFY2(r.menu, r.errors.empty() ? "" : r.errors.front().c_str());
        QCOMPARE(r.warnings, (std::vector<std::string>{"m/knob: unknown control type \"knob\"; the slice is dimmed"}));
        PieStateMachine pie;
        int ran = 0;
        Callbacks cb;
        cb.activated = [&ran](const Path &, const MenuItem &) {
            ++ran;
        };
        pie.setCallbacks(cb);
        pie.setControlsAvailable(true);
        pie.summon(*r.menu, centre, screen, Mode::NodeChain, false);
        QCOMPARE(pie.levels().back().geometry.slices.size(), std::size_t(3)); // in its place
        QVERIFY(!pie.levels().back().geometry.slices[1].enabled);
        QCOMPARE(pie.dimmedLevels().front().ids, std::vector<std::string>{"knob"});
        // Never chosen: nobody knows what its action would do.
        QVERIFY(pie.setEnabled({"knob"}, true));
        pie.chooseItem(1);
        pie.step(1);
        pie.step(1);
        QCOMPARE(pie.aimed(), std::optional<std::size_t>(2)); // stepped over
        QCOMPARE(ran, 0);
        QVERIFY(pie.isOpen());
        // Written back as it was read.
        const MenuReadResult again = readMenu(writeMenu(*r.menu));
        QVERIFY(again.menu && *again.menu == *r.menu);
        // A type that is none at all, and a root nothing can be made of.
        QVERIFY(!readMenuItem(R"({"id":"a","label":"A","control":{"type":7}})").item);
        QVERIFY(!readMenuItem(R"({"id":"a","label":"A","control":{}})").item);
        QVERIFY(!readMenu(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"m","label":"M","control":{"type":"knob"}}})").menu);
    }

    // ---- The room a control needs ----

    void aControlKeepsItsOrbitsOnScreen()
    {
        Menu menu = testmenus::flat(3);
        menu.root.items[0] = item(playing);
        for (const bool own : {false, true}) {
            PieStateMachine pie;
            pie.setControlsAvailable(true);
            pie.setSeparateControlZoom(own);
            int moves = 0, changes = 0;
            Callbacks cb;
            cb.controlGeometryChanged = [&moves] {
                ++moves;
            };
            cb.changed = [&changes] {
                ++changes;
            };
            pie.setCallbacks(cb);
            const Room pills{190, 210, 190, 170}; // at zoom 1
            pie.setControlRoom(pills); // no control: nothing
            pie.summon(menu, {960, 175}, screen, Mode::NodeChain, false);
            pie.setControlRoom(pills);
            QVERIFY(!pie.controlRoom());
            pie.chooseItem(0);
            QVERIFY(pie.controlActive());
            const double usual = pie.metrics().radius + pie.metrics().rimOverhang;
            QCOMPARE(pie.controlGeometry().center.y, std::max(175.0, usual));
            moves = changes = 0;
            pie.setControlRoom(pills);
            QCOMPARE(pie.controlGeometry().center.y, 210.0); // moved down just enough
            QCOMPARE(pie.controlGeometry().center.x, 960.0);
            QCOMPARE(moves, 1);
            QCOMPARE(changes, 0);
            pie.setControlRoom(pills); // the same: nothing moves
            QCOMPARE(moves, 1);
            // It grows with the control's zoom.
            pie.zoomBy(3);
            QVERIFY(std::abs(pie.controlGeometry().center.y - 210 * pie.controlZoom()) < 1e-9);
            pie.zoomBy(-3);
            // The pills went: back toward its pie's place. Never less than the rim.
            pie.setControlRoom(Room{0, 0, 0, 0});
            QCOMPARE(pie.controlGeometry().center.y, 175.0);
            pie.setControlRoom(Room{190, std::numeric_limits<double>::quiet_NaN(), 190, 190});
            QCOMPARE(pie.controlGeometry().center.y, 175.0);
            pie.setControlRoom(std::nullopt);
            QCOMPARE(pie.controlGeometry().center.y, std::max(175.0, usual));
            // The next control starts without.
            pie.setControlRoom(pills);
            pie.back();
            QVERIFY(!pie.controlRoom());
            pie.chooseItem(0);
            QVERIFY(!pie.controlRoom());
            QCOMPARE(pie.controlGeometry().center.y, std::max(175.0, usual));
        }
        // A screen too small for it: still somewhere, its top left in view.
        PieStateMachine small;
        small.setControlsAvailable(true);
        small.summon(menu, {100, 100}, {0, 0, 200, 200}, Mode::NodeChain, false);
        small.chooseItem(0);
        small.setControlRoom(Room{190, 210, 190, 170});
        QCOMPARE(small.controlGeometry().center.x, 190.0);
        QCOMPARE(small.controlGeometry().center.y, 210.0);
    }

    // ---- One slice replaced ----

    void aSliceChangesInPlace()
    {
        Pie p(nothing);
        p.pie.pointerMoved(p.at(0));
        const PieGeometry before = p.pie.levels().back().geometry;
        const double zoom = p.pie.zoom();
        p.changes = 0;
        QVERIFY(p.pie.setItem({"music"}, item(starts)));
        QCOMPARE(p.changes, 1);
        QCOMPARE(p.replaced, 1);
        const PieGeometry &after = p.pie.levels().back().geometry;
        QCOMPARE(after.center.x, before.center.x);
        QCOMPARE(after.center.y, before.center.y);
        QCOMPARE(after.radius, before.radius);
        for (std::size_t i = 0; i < before.slices.size(); ++i) {
            QCOMPARE(after.slices[i].from, before.slices[i].from);
            QCOMPARE(after.slices[i].to, before.slices[i].to);
        }
        QVERIFY(!before.slices[1].enabled && after.slices[1].enabled);
        QCOMPARE(p.pie.zoom(), zoom);
        QCOMPARE(p.pie.aimed(), std::optional<std::size_t>(0));
        QCOMPARE(p.slice(1).description, std::string("Open Elisa"));
        // The aimed one keeps its aim, and the hub its words up to date.
        p.pie.pointerMoved(p.at(1));
        QCOMPARE(p.pie.hubDescription(), std::string("Open Elisa"));
        QVERIFY(p.pie.setItem({"music"}, item(playing)));
        QCOMPARE(p.pie.aimed(), std::optional<std::size_t>(1));
        QCOMPARE(p.pie.hubDescription(), std::string());
        // One that can no longer be chosen loses it.
        QVERIFY(p.pie.setItem({"music"}, item(nothing)));
        QVERIFY(!p.pie.aimed());
        // The same again: nothing to draw.
        p.changes = 0;
        QVERIFY(p.pie.setItem({"music"}, item(nothing)));
        QCOMPARE(p.changes, 0);
        // A quick-select that was refused, and now would not be.
        QVERIFY(!p.pie.quickSelect("Meta+M"));
        QVERIFY(p.pie.refused());
        QVERIFY(p.pie.setItem({"music"}, item(playing)));
        QVERIFY(!p.pie.refused());
        QVERIFY(p.closed.empty() && p.activated.empty());
    }

    void whatItRefuses()
    {
        Pie p;
        const MenuItem before = p.slice(1);
        QVERIFY(!p.pie.setItem({}, item(playing))); // the root
        QVERIFY(!p.pie.setItem({"nobody"}, item(playing)));
        QVERIFY(!p.pie.setItem({"apps"}, item(playing))); // another id
        QVERIFY(p.slice(1) == before);
        p.pie.dismiss();
        QVERIFY(!p.pie.setItem({"music"}, item(playing)));
    }

    void insideAnOpenSubmenu()
    {
        Pie p;
        p.click(2);
        QCOMPARE(p.pie.levels().size(), std::size_t(2));
        QVERIFY(p.pie.setItem({"apps", "b"}, item(R"({"id":"b","label":"Better","action":{"type":"run"}})")));
        QCOMPARE(p.slice(1).label, std::string("Better"));
        // The one it was opened from waits; so does a change to it meanwhile.
        QVERIFY(p.pie.setItem({"apps"}, item(R"({"id":"apps","label":"First","action":{"type":"run"}})")));
        QVERIFY(p.pie.setItem({"apps"}, item(R"({"id":"apps","label":"Apps now","action":{"type":"run"}})")));
        QVERIFY(p.pie.setDescription({"apps"}, "Newer"));
        QCOMPARE(p.pie.levels().back().item->label, std::string("Apps"));
        QCOMPARE(p.slice(1).label, std::string("Better"));
        p.pie.back();
        QCOMPARE(p.slice(2).label, std::string("Apps now"));
        QCOMPARE(p.slice(2).description, std::string("Newer"));
        QVERIFY(!p.slice(2).isSubmenu());
        QCOMPARE(p.pie.aimed(), std::optional<std::size_t>(2));
        QVERIFY(!p.pie.itemsWaiting());
    }

    void whileItsControlIsOpen()
    {
        Pie p(playing);
        p.click(1);
        QVERIFY(p.pie.controlActive());
        const MenuItem *control = p.pie.openControl();
        // The last player went away: the slice is another, the control still up.
        QVERIFY(p.pie.setItem({"music"}, item(starts)));
        QCOMPARE(p.pie.openControl(), control);
        QCOMPARE(control->control.type, ControlType::Music);
        // Others change meanwhile.
        QVERIFY(p.pie.setItem({"0"}, item(R"({"id":"0","label":"Other","action":{"type":"run"}})")));
        QVERIFY(p.pie.controlActive());
        p.pie.back();
        QCOMPARE(p.slice(1).description, std::string("Open Elisa"));
        QCOMPARE(p.slice(0).label, std::string("Other"));
        QCOMPARE(p.pie.aimed(), std::optional<std::size_t>(1));
        // Closed with one waiting: the next pie is as summoned.
        QVERIFY(p.pie.setItem({"music"}, item(playing)));
        p.click(1);
        QVERIFY(p.pie.setItem({"music"}, item(nothing)));
        p.pie.dismiss();
        p.open(playing);
        QVERIFY(!p.pie.itemsWaiting() && p.slice(1).isControl());
    }

    void whileItIsPulled()
    {
        const char *const other = R"({"id":"off","label":"Restart","control":{"type":"pull"},"action":{"type":"restart"}})";
        Pie p;
        p.pie.pointerMoved(p.at(4));
        p.pie.pointerPressed(p.at(4));
        QVERIFY(p.pie.setPullAngle(4, 200));
        QVERIFY(p.pie.setItem({"off"}, item(other)));
        QCOMPARE(p.slice(4).label, std::string("Power off"));
        // Let go at the notch: what was pulled runs, not what waits.
        p.pie.pointerCancelled();
        p.pie.endPull();
        QCOMPARE(p.slice(4).label, std::string("Power off"));
        std::string ran;
        Callbacks cb;
        cb.activated = [&ran](const Path &, const MenuItem &i) {
            ran = i.action.type;
        };
        p.pie.setCallbacks(cb);
        QVERIFY(p.pie.confirmPull(4));
        QCOMPARE(ran, std::string("off"));
        // Let go before it: then it takes its place.
        Pie q;
        q.pie.pointerMoved(q.at(4));
        q.pie.pointerPressed(q.at(4));
        QVERIFY(q.pie.setItem({"off"}, item(other)));
        q.pie.settleItems(); // still held
        QCOMPARE(q.slice(4).label, std::string("Power off"));
        q.pie.pointerReleased(q.at(4));
        q.pie.settleItems();
        QCOMPARE(q.slice(4).label, std::string("Restart"));
        QVERIFY(q.activated.empty() && q.pie.isOpen());
    }

    // ---- An action that stays ----

    void itStaysUntilTheHostIsDone()
    {
        Pie p;
        p.click(1);
        QCOMPARE(p.activated, std::vector<Path>{{"music"}});
        QVERIFY(p.pie.isOpen() && p.closed.empty());
        QCOMPARE(p.pie.pending(), Path{"music"});
        // Every other choice does nothing; aiming works.
        p.click(1);
        p.click(0);
        p.click(2);
        p.pie.select();
        p.pie.chooseItem(0);
        QVERIFY(!p.pie.quickSelect("Meta+M"));
        QVERIFY(!p.pie.confirmPull(4));
        QCOMPARE(p.activated.size(), std::size_t(1));
        QCOMPARE(p.pie.levels().size(), std::size_t(1));
        p.pie.pointerMoved(p.at(0));
        QCOMPARE(p.pie.aimed(), std::optional<std::size_t>(0));
        p.pie.done();
        QCOMPARE(p.closed, std::vector<CloseReason>{CloseReason::Chosen});
        QVERIFY(p.pie.pending().empty());
    }

    void everyWayOfChoosing()
    {
        Pie p;
        p.pie.pointerMoved(p.at(1));
        p.pie.select(); // Enter
        QVERIFY(p.pie.isOpen() && p.activated.size() == 1);
        p.open();
        QVERIFY(p.pie.pending().empty()); // a new pie starts clean
        QVERIFY(p.pie.quickSelect("Meta+M"));
        QVERIFY(p.pie.isOpen() && p.activated.size() == 2);
        // A held stroke: summoned with the press, let go on the slice.
        p.open(starts, true);
        p.pie.pointerMoved(p.at(1));
        p.pie.pointerReleased(p.at(1));
        QVERIFY(p.pie.isOpen() && p.activated.size() == 3);
        QCOMPARE(p.pie.pending(), Path{"music"});
        QVERIFY(!p.pie.held());
        // Esc and a click outside close as ever; a late done() says nothing.
        p.pie.back();
        QCOMPARE(p.closed, std::vector<CloseReason>{CloseReason::Cancelled});
        QVERIFY(p.pie.pending().empty());
        p.pie.done();
        QCOMPARE(p.closed.size(), std::size_t(1));
        p.open();
        p.click(1);
        p.pie.dismiss();
        QCOMPARE(p.closed.back(), CloseReason::Dismissed);
    }

    void itDidNotWork()
    {
        Pie p;
        p.pie.done("Nothing is under way");
        QVERIFY(p.pie.isOpen() && p.pie.actionError().empty());
        p.click(1);
        p.pie.done("Elisa did not start");
        QVERIFY(p.pie.isOpen() && p.closed.empty() && p.pie.pending().empty());
        QCOMPARE(p.pie.hubLabel(), std::string("Music"));
        QCOMPARE(p.pie.hubDescription(), std::string("Elisa did not start"));
        QCOMPARE(p.pie.hubSpokenDescription(), std::string("Elisa did not start"));
        // A pointer that trembles on the slice leaves it; another slice doesn't.
        const Point on = p.at(1);
        p.pie.pointerMoved({on.x + 1, on.y});
        QCOMPARE(p.pie.actionError(), std::string("Elisa did not start"));
        p.pie.pointerMoved(p.at(0));
        QVERIFY(p.pie.actionError().empty());
        QCOMPARE(p.pie.hubLabel(), std::string("Item 0"));
        // Again, with the aim elsewhere when it fails: the hub still names it.
        p.click(1);
        p.pie.pointerMoved(p.at(0));
        p.pie.done("Elisa did not start");
        QCOMPARE(p.pie.hubLabel(), std::string("Music"));
        QCOMPARE(p.activated.size(), std::size_t(2));
        p.click(1); // and once more
        QVERIFY(p.pie.actionError().empty());
        QCOMPARE(p.activated.size(), std::size_t(3));
        p.pie.done();
        QCOMPARE(p.closed.size(), std::size_t(1));
    }

    void doneFromInsideTheCallback()
    {
        Pie p;
        p.whenActivated = [&p] {
            p.pie.done();
        };
        p.click(1);
        QCOMPARE(p.closed, std::vector<CloseReason>{CloseReason::Chosen});
        p.whenActivated = [&p] {
            p.pie.done("No");
        };
        p.open();
        p.click(1);
        QVERIFY(p.pie.isOpen());
        QCOMPARE(p.pie.actionError(), std::string("No"));
        p.whenActivated = [&p] { // another pie in its place
            p.whenActivated = nullptr;
            p.open();
        };
        p.click(1);
        QVERIFY(p.pie.isOpen() && p.pie.pending().empty());
        QCOMPARE(p.closed.size(), std::size_t(1));
    }

    void theSliceMayChangeMeanwhile()
    {
        // What happens: the app is up, its player appears, then the job ends.
        Pie p;
        p.click(1);
        QVERIFY(p.pie.setItem({"music"}, item(playing)));
        QCOMPARE(p.pie.pending(), Path{"music"});
        p.click(1); // still under way: the control does not open
        QVERIFY(!p.pie.controlActive());
        p.pie.done();
        QCOMPARE(p.closed.size(), std::size_t(1));
    }

    void staysInTheFormat()
    {
        QVERIFY(item(starts).action.stays);
        Menu menu = testmenus::flat(2);
        menu.root.items[0] = item(starts);
        const MenuReadResult r = readMenu(writeMenu(menu));
        QVERIFY(r.menu && *r.menu == menu);
        QVERIFY(QByteArray::fromStdString(writeMenu(menu)).contains("\"stays\": true"));
        QVERIFY(!QByteArray::fromStdString(writeMenu(testmenus::flat(2))).contains("stays"));
        QVERIFY(!readMenuItem(R"({"id":"a","label":"A","action":{"type":"x","stays":"yes"}})").item);
        QVERIFY(!readMenuItem(R"({"id":"a","label":"A","control":{"type":"flip"},"action":{"type":"x","stays":true}})").item);
        QVERIFY(!readMenuItem(R"({"id":"a","label":"A","control":{"type":"pull"},"action":{"type":"x","stays":true}})").item);
        QVERIFY(!readMenuItem("[1]").item && !readMenuItem("{").item);
    }
};

QTEST_GUILESS_MAIN(LiveItemsTest)
#include "liveitems_test.moc"
