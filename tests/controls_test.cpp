// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Controls are slices (menu format version 2): control slices open in the
// pie's place and leave their input to tick-tock-controls (rule 2.7), levels of
// more than eight become a reel (rule 2.21), and flip slices are switches
// (rules 2.12, 2.26).

#include "menuformat.h"
#include "statemachine.h"
#include "testmenus.h"

#include <QFile>
#include <QTest>

using namespace ticktock::pieengine;

namespace
{
const Rect screen{0, 0, 1920, 1080};
const Point centre{960, 540};

struct Recorder {
    std::vector<std::string> activated;
    std::vector<CloseReason> closed;
    std::vector<std::pair<std::string, bool>> toggled;

    Callbacks callbacks()
    {
        Callbacks cb;
        cb.activated = [this](const std::vector<std::string> &path, const MenuItem &) {
            activated.push_back(join(path));
        };
        cb.closed = [this](CloseReason r) {
            closed.push_back(r);
        };
        cb.toggled = [this](const std::vector<std::string> &path, const MenuItem &, bool checked) {
            toggled.emplace_back(join(path), checked);
        };
        return cb;
    }
    static std::string join(const std::vector<std::string> &path)
    {
        std::string s;
        for (const std::string &p : path) {
            s += (s.empty() ? "" : "/") + p;
        }
        return s;
    }
};

MenuItem control(const std::string &id, ControlType type, const std::string &binding)
{
    MenuItem m;
    m.id = id;
    m.label = id;
    m.control.type = type;
    m.control.binding = binding;
    return m;
}

// Slice 0 a dial, 1 a flip slice (on), 2 a flip slice (off), 3 a submenu of
// twelve, 4 a pull past the rim, 5 a plain leaf, 6 a submenu of three.
Menu mixed()
{
    Menu menu;
    menu.root.id = "root";
    menu.root.label = "Quick";
    menu.root.items.push_back(control("volume", ControlType::Dial, "output-volume"));
    MenuItem wifi = control("wifi", ControlType::Flip, "wifi");
    wifi.checked = true;
    menu.root.items.push_back(wifi);
    menu.root.items.push_back(control("mute", ControlType::Flip, "output-mute"));
    MenuItem many;
    many.id = "many";
    many.label = "Many";
    many.items = testmenus::leaves("m", 12);
    menu.root.items.push_back(many);
    MenuItem pull = control("delete", ControlType::Pull, "");
    pull.action.type = "file.delete";
    menu.root.items.push_back(pull);
    menu.root.items.push_back(testmenus::leaves("leaf", 1).front());
    MenuItem few;
    few.id = "few";
    few.label = "Few";
    few.items = testmenus::leaves("f", 3);
    few.items[0].items = testmenus::leaves("g", 2);
    few.items[0].action = {};
    menu.root.items.push_back(few);
    return menu;
}

// The point on slice `i`'s centre line, just inside the rim of the newest level.
Point onSlice(const PieStateMachine &pie, std::size_t i)
{
    const PieGeometry &g = pie.levels().back().geometry;
    return pointAt(g.center, g.slices[i].center, (g.innerRadius + g.radius) / 2);
}

void click(PieStateMachine &pie, Point p)
{
    pie.pointerMoved(p);
    pie.pointerPressed(p);
    pie.pointerReleased(p);
}
} // namespace

class ControlsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void formatVersion2RoundTrip()
    {
        const std::string json = writeMenu(mixed());
        QVERIFY(json.find("\"version\": 2") != std::string::npos);
        const MenuReadResult r = readMenu(json);
        QVERIFY2(r.menu.has_value(), r.errors.empty() ? "" : r.errors.front().c_str());
        QCOMPARE(*r.menu, mixed());
        QVERIFY(r.warnings.empty());
    }

    void documentedExampleReads()
    {
        QFile f(QStringLiteral(EXAMPLE_CONTROLS));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const MenuReadResult r = readMenu(f.readAll().toStdString());
        QVERIFY2(r.menu.has_value(), r.errors.empty() ? "" : r.errors.front().c_str());
        QVERIFY(r.warnings.empty());
        QCOMPARE(r.menu->root.items[0].control.type, ControlType::Dial);
        QVERIFY(r.menu->root.items[3].checked);
    }

    void version1IgnoresControls()
    {
        // A version 1 reader never knew these keys: they warn and are skipped.
        const MenuReadResult r = readMenu(R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"r","label":"R","items":[
            {"id":"v","label":"Volume","control":{"type":"dial","binding":"output-volume"},"checked":true}]}})");
        QVERIFY(r.menu.has_value());
        QCOMPARE(r.menu->root.items[0].control.type, ControlType::None);
        QCOMPARE(r.warnings.size(), std::size_t(2));
    }

    // LW-38 (the Timepiece's status pie): a plain slice may be checked, as
    // a radio group's current choice. It reads, chooses like any slice (no
    // flip), and the host moves the mark with setChecked(); a control other
    // than a flip still cannot carry it.
    void checkedPlainSliceIsARadioChoice()
    {
        const MenuReadResult r = readMenu(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"out","label":"Output","items":[
            {"id":"speakers","label":"Speakers","checked":true,"action":{"type":"audio.output","args":{"id":"speakers"}}},
            {"id":"headphones","label":"Headphones","action":{"type":"audio.output","args":{"id":"headphones"}}}]}})");
        QVERIFY2(r.menu.has_value(), r.errors.empty() ? "" : r.errors.front().c_str());
        QVERIFY(r.menu->root.items[0].checked);
        QVERIFY(!r.menu->root.items[0].isFlip());
        // Written back out, the mark survives.
        const MenuReadResult again = readMenu(writeMenu(*r.menu));
        QVERIFY(again.menu.has_value());
        QVERIFY(again.menu->root.items[0].checked);

        Recorder rec;
        PieStateMachine pie({}, rec.callbacks());
        pie.summon(*r.menu, centre, screen, Mode::NodeChain, false);
        QCOMPARE(pie.checkedCount(), std::size_t(0)); // the switch count is for flips only
        // Choosing the other output runs its action and closes; no flip.
        click(pie, onSlice(pie, 1));
        QCOMPARE(rec.activated.size(), std::size_t(1));
        QVERIFY(rec.toggled.empty());
        QVERIFY(!pie.isOpen());
        // The host moves the mark.
        pie.summon(*r.menu, centre, screen, Mode::NodeChain, false);
        QVERIFY(pie.setChecked({"speakers"}, false));
        QVERIFY(pie.setChecked({"headphones"}, true));
        QVERIFY(!pie.levels().front().item->items[0].checked);
        QVERIFY(pie.levels().front().item->items[1].checked);
        QVERIFY(!pie.setChecked({"nothing"}, true));
    }

    void validation_data()
    {
        QTest::addColumn<QString>("item");
        QTest::addColumn<QString>("error");
        QTest::newRow("unknown type") << R"({"id":"a","label":"A","control":{"type":"knob"}})" << "\"control\" must be an object";
        QTest::newRow("dial without binding") << R"({"id":"a","label":"A","control":{"type":"dial"}})" << "needs a binding";
        QTest::newRow("dial with items") << R"({"id":"a","label":"A","control":{"type":"dial","binding":"x"},"items":[{"id":"b","label":"B"}]})"
                                         << "has no items and no action";
        QTest::newRow("flip with items") << R"({"id":"a","label":"A","control":{"type":"flip"},"items":[{"id":"b","label":"B"}]})"
                                         << "a flip slice cannot have items";
        QTest::newRow("checked dial") << R"({"id":"a","label":"A","control":{"type":"dial","binding":"x"},"checked":true})" << "a dial cannot be checked";
        QTest::newRow("empty reel") << R"({"id":"a","label":"A","control":{"type":"reel"}})" << "a reel needs items";
        QTest::newRow("pull without action") << R"({"id":"a","label":"A","control":{"type":"pull"}})" << "needs the action it confirms";
    }
    void validation()
    {
        QFETCH(QString, item);
        QFETCH(QString, error);
        const std::string doc = R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"r","label":"R","items":[)" + item.toStdString() + "]}}";
        const MenuReadResult r = readMenu(doc);
        QVERIFY(!r.menu.has_value());
        QVERIFY2(!r.errors.empty() && r.errors.front().find(error.toStdString()) != std::string::npos, r.errors.empty() ? "" : r.errors.front().c_str());
    }

    void withoutControlsAsVersion1()
    {
        // A host without tick-tock-controls: lists for long levels, control
        // slices dimmed, as before.
        PieStateMachine pie;
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.summon(testmenus::flat(12), centre, screen, Mode::NodeChain, false);
        QCOMPARE(pie.levels().back().geometry.form, PieForm::List);
        QVERIFY(!pie.controlActive());

        pie.summon(mixed(), centre, screen, Mode::NodeChain, false);
        QVERIFY(!pie.levels().back().geometry.slices[0].enabled);
        click(pie, onSlice(pie, 0));
        QVERIFY(pie.isOpen());
        QCOMPARE(pie.levels().size(), std::size_t(1));
        pie.step(1);
        QCOMPARE(pie.aimed(), std::optional<std::size_t>(1)); // steps skip the dimmed dial
    }

    void longRootIsAReel()
    {
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.summon(testmenus::flat(12), centre, screen, Mode::NodeChain, false, /*buttonHeld*/ true);
        QCOMPARE(pie.levels().back().geometry.form, PieForm::Reel);
        QVERIFY(pie.controlActive());
        QCOMPARE(pie.levels().back().geometry.slices.size(), std::size_t(12));
        // The reel's input is its own: the engine ignores pointer and keys.
        pie.pointerReleased(centre);
        pie.step(1);
        pie.select();
        QVERIFY(pie.isOpen());
        QVERIFY(rec.activated.empty());
        // The reel's pick at its marker.
        pie.chooseItem(7);
        QCOMPARE(rec.activated, std::vector<std::string>{"7"});
        QCOMPARE(rec.closed, std::vector<CloseReason>{CloseReason::Chosen});
    }

    void reelBackClosesAtTheTop()
    {
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.summon(testmenus::flat(9), centre, screen, Mode::NodeChain, false);
        pie.back();
        QCOMPARE(rec.closed, std::vector<CloseReason>{CloseReason::Cancelled});
    }

    void longSubmenuOpensAReelInPlace()
    {
        for (Mode mode : {Mode::NodeChain, Mode::ChildRing}) {
            PieStateMachine pie;
            pie.setControlsAvailable(true);
            Recorder rec;
            pie.setCallbacks(rec.callbacks());
            pie.summon(mixed(), centre, screen, mode, false);
            const Point hub = pie.levels().back().geometry.center;
            click(pie, onSlice(pie, 3));
            QCOMPARE(pie.levels().size(), std::size_t(2));
            QVERIFY(pie.levels().back().inPlace);
            QCOMPARE(pie.levels().back().geometry.form, PieForm::Reel);
            QCOMPARE(pie.levels().back().geometry.center.x, hub.x); // the pie's place, not a node
            QCOMPARE(pie.levels().back().geometry.center.y, hub.y);
            // Back restores the pie it replaced, aimed at the reel's slice.
            pie.back();
            QCOMPARE(pie.levels().size(), std::size_t(1));
            QCOMPARE(pie.aimed(), std::optional<std::size_t>(3));
            QVERIFY(pie.isOpen());
        }
    }

    void strokeDoesNotOpenAReelAsANode()
    {
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        pie.summon(mixed(), centre, screen, Mode::NodeChain, false, true);
        const PieGeometry &g = pie.levels().back().geometry;
        const double far = g.radius + pie.metrics().commitDistancePx() + 40;
        pie.pointerMoved(pointAt(g.center, g.slices[3].center, far));
        QCOMPARE(pie.levels().size(), std::size_t(1)); // crossing opens no node
        pie.pointerReleased(pointAt(g.center, g.slices[3].center, far));
        QVERIFY(pie.controlActive()); // the release opens it in place
    }

    void submenuFromAReel()
    {
        // Choosing a submenu on a reel opens it in the reel's place; in child
        // ring mode its own submenus ring around it.
        Menu menu = testmenus::flat(10);
        menu.root.items[2].action = {};
        menu.root.items[2].items = testmenus::deep(3, 2).root.items;
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        pie.summon(menu, centre, screen, Mode::ChildRing, false);
        const Point hub = pie.levels().back().geometry.center;
        pie.chooseItem(2);
        QCOMPARE(pie.levels().size(), std::size_t(2));
        QVERIFY(!pie.controlActive());
        QCOMPARE(pie.levels().back().geometry.form, PieForm::Full);
        QCOMPARE(pie.levels().back().geometry.center.x, hub.x);
        pie.step(1);
        pie.select();
        QCOMPARE(pie.levels().size(), std::size_t(3));
        QCOMPARE(pie.levels().back().geometry.innerRadius, pie.metrics().radius + pie.metrics().childRingGap); // first ring around it, just outside
        pie.back();
        pie.back();
        QVERIFY(pie.controlActive()); // back on the reel
        QCOMPARE(pie.aimed(), std::optional<std::size_t>(2));
    }

    void dialOpensInPlace()
    {
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.summon(mixed(), centre, screen, Mode::NodeChain, false, /*buttonHeld*/ true);
        // A stroke from the hub that ends on the dial: it opens, and the held
        // press is reset (rule 2.7).
        const Point p = onSlice(pie, 0);
        pie.pointerMoved(p);
        pie.pointerReleased(p);
        QCOMPARE(pie.levels().size(), std::size_t(2));
        QCOMPARE(pie.levels().back().geometry.form, PieForm::Control);
        QCOMPARE(pie.levels().back().item->control.binding, std::string("output-volume"));
        QVERIFY(pie.controlActive());
        QCOMPARE(pie.hubLabel(), std::string("volume"));
        click(pie, pointAt(pie.levels().back().geometry.center, 0, 100)); // ignored: the dial's own input
        QCOMPARE(pie.levels().size(), std::size_t(2));
        pie.back();
        QCOMPARE(pie.levels().size(), std::size_t(1));
        QCOMPARE(pie.aimed(), std::optional<std::size_t>(0));
        pie.select(); // Enter opens it again
        QVERIFY(pie.controlActive());
        pie.done();
        QCOMPARE(rec.closed, std::vector<CloseReason>{CloseReason::Chosen});
        QVERIFY(rec.activated.empty());
    }

    void flipSlices()
    {
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.summon(mixed(), centre, screen, Mode::NodeChain, false);
        QVERIFY(pie.hasFlipSlices());
        QCOMPARE(pie.checkedCount(), std::size_t(1));
        // A click flips it and the pie stays open.
        click(pie, onSlice(pie, 2));
        QVERIFY(pie.isOpen());
        QCOMPARE(rec.toggled.back(), std::make_pair(std::string("mute"), true));
        QCOMPARE(pie.checkedCount(), std::size_t(2));
        click(pie, onSlice(pie, 1));
        QCOMPARE(rec.toggled.back(), std::make_pair(std::string("wifi"), false));
        // Keys flip too, and stay open.
        pie.step(1); // from wifi to mute
        pie.select();
        QCOMPARE(rec.toggled.back(), std::make_pair(std::string("mute"), false));
        QVERIFY(pie.isOpen());
        QVERIFY(rec.closed.empty());
        // The bound value changed elsewhere.
        QVERIFY(pie.setChecked({"wifi"}, true));
        QCOMPARE(pie.checkedCount(), std::size_t(1));
        // A plain slice takes a radio mark (LW-38), which is no switch: the
        // count of what is on stays the flips'.
        QVERIFY(pie.setChecked({"leaf0"}, true));
        QCOMPARE(pie.checkedCount(), std::size_t(1));
        QVERIFY(pie.setChecked({"leaf0"}, false));
        QVERIFY(!pie.setChecked({"nothing"}, true));
        // A stroke that ends on a flip slice flips it and closes (rule 2.26).
        pie.pointerPressed(pie.levels().back().geometry.center);
        pie.pointerMoved(onSlice(pie, 2));
        pie.pointerReleased(onSlice(pie, 2));
        QCOMPARE(rec.toggled.back(), std::make_pair(std::string("mute"), true));
        QCOMPARE(rec.closed, std::vector<CloseReason>{CloseReason::Chosen});
        QVERIFY(rec.activated.empty());
    }

    void flipInsideAReelStaysOpen()
    {
        Menu menu = testmenus::flat(10);
        menu.root.items[4] = control("dnd", ControlType::Flip, "");
        menu.root.items[4].label = "Do not disturb";
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.summon(menu, centre, screen, Mode::NodeChain, false);
        pie.chooseItem(4);
        QCOMPARE(rec.toggled.back(), std::make_pair(std::string("dnd"), true));
        QVERIFY(pie.isOpen());
        QVERIFY(pie.controlActive());
    }

    void pullIsDimmedWithoutControls()
    {
        PieStateMachine pie; // no control host: nothing could pull it
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        pie.summon(mixed(), centre, screen, Mode::NodeChain, false);
        QVERIFY(!pie.levels().back().geometry.slices[4].enabled);
        click(pie, onSlice(pie, 4));
        QVERIFY(!pie.confirmPull(4));
        QVERIFY(rec.activated.empty());
        QVERIFY(pie.isOpen());
    }

    void pullOnlyRunsWhenConfirmed()
    {
        // Rule 2.14: a click, a stroke, Enter or the shortcut aims a pull
        // slice but never runs it; only the pull to its notch does.
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        Recorder rec;
        pie.setCallbacks(rec.callbacks());
        Menu menu = mixed();
        menu.root.items[4].shortcut = "Del";
        pie.summon(menu, centre, screen, Mode::NodeChain, false);
        QVERIFY(pie.levels().back().geometry.slices[4].enabled);
        click(pie, onSlice(pie, 4));
        QCOMPARE(pie.aimed(), std::optional<std::size_t>(4));
        pie.select();
        QVERIFY(pie.quickSelect("Del"));
        pie.chooseItem(4);
        QVERIFY(rec.activated.empty());
        QVERIFY(pie.isOpen());
        // A summoning stroke that ends on it leaves the pie open too.
        pie.summon(menu, centre, screen, Mode::NodeChain, false, true);
        QVERIFY(pie.held());
        pie.pointerMoved(onSlice(pie, 4));
        pie.pointerReleased(onSlice(pie, 4));
        QVERIFY(!pie.held());
        QVERIFY(rec.activated.empty());
        QVERIFY(pie.isOpen());
        // Not a pull slice: refused.
        QVERIFY(!pie.confirmPull(5));
        QVERIFY(!pie.confirmPull(99));
        QVERIFY(pie.isOpen());
        QVERIFY(pie.confirmPull(4));
        QCOMPARE(rec.activated, std::vector<std::string>{"delete"});
        QCOMPARE(rec.closed.back(), CloseReason::Chosen);
        QVERIFY(!pie.isOpen());
    }

    // The maintainer's 13:36 build (2026-12-10): after one confirmed Remove
    // through the Table's widget pie, no later pie's Remove would run; since
    // #104 it does. A finished pull leaves nothing behind: confirmed or
    // cancelled (endPull, Esc), the next pie's pull, on the same machine or
    // another, turns and confirms as the first did.
    void pullConfirmsAgainAfterAPull()
    {
        Recorder rec;
        PieStateMachine pie;
        pie.setControlsAvailable(true);
        pie.setCallbacks(rec.callbacks());
        const auto pullOnce = [&](PieStateMachine &p, const char *where) {
            p.summon(mixed(), centre, screen, Mode::NodeChain, false, true);
            QVERIFY2(p.isOpen(), where);
            QVERIFY2(!p.controlActive(), where);
            QCOMPARE(p.levels().back().rotation, 0.0);
            QVERIFY2(p.levels().back().geometry.slices[4].enabled, where);
            p.pointerMoved(onSlice(p, 4));
            QVERIFY2(p.setPullAngle(4, 180), where);
            QVERIFY2(p.levels().back().rotation != 0, where);
            const std::size_t before = rec.activated.size();
            QVERIFY2(p.confirmPull(4), where);
            p.endPull(); // as tick-tock-controls ends every pull
            QCOMPARE(rec.activated.size(), before + 1);
            QCOMPARE(rec.activated.back(), std::string("delete"));
            QCOMPARE(rec.closed.back(), CloseReason::Chosen);
            QVERIFY2(!p.isOpen(), where);
        };
        pullOnce(pie, "first pull");
        pullOnce(pie, "second pull, same machine");
        PieStateMachine other;
        other.setControlsAvailable(true);
        other.setCallbacks(rec.callbacks());
        pullOnce(other, "a pull on another machine");
        pullOnce(pie, "the first machine again");

        // Cancelled: released early (endPull with the pie still open), then
        // pulled again in the same pie.
        pie.summon(mixed(), centre, screen, Mode::NodeChain, false, true);
        QVERIFY(pie.setPullAngle(4, 200));
        pie.endPull();
        QCOMPARE(pie.levels().back().rotation, 0.0);
        QVERIFY(pie.isOpen());
        const std::size_t before = rec.activated.size();
        QVERIFY(pie.setPullAngle(4, 150));
        QVERIFY(pie.confirmPull(4));
        pie.endPull();
        QCOMPARE(rec.activated.size(), before + 1);
        QVERIFY(!pie.isOpen());

        // Cancelled by closing (Esc) mid-pull, then a new pie's pull.
        pie.summon(mixed(), centre, screen, Mode::NodeChain, false, true);
        QVERIFY(pie.setPullAngle(4, 90));
        pie.dismiss();
        pie.endPull();
        QVERIFY(!pie.isOpen());
        QCOMPARE(rec.activated.size(), before + 1);
        pullOnce(pie, "a pull after one cancelled by Esc");
        pullOnce(other, "the other machine after a cancel");
    }

    // Decision 46 (Timepiece): an item still loading is `busy` (format
    // version 2, additive): it keeps its slot, takes no aim and cannot be
    // chosen; looks show a spinner in place of its icon.
    void busyItems()
    {
        const MenuReadResult r = readMenu(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"wifi","label":"Wi-Fi","items":[
            {"id":"scan","label":"Searching…","busy":true},
            {"id":"home","label":"Home network","action":{"type":"net.join"}}]}})");
        QVERIFY2(r.menu.has_value(), r.errors.empty() ? "" : r.errors.front().c_str());
        QVERIFY(r.warnings.empty());
        QVERIFY(r.menu->root.items[0].busy);
        QVERIFY(!r.menu->root.items[1].busy);
        // Round trip.
        const MenuReadResult again = readMenu(writeMenu(*r.menu));
        QVERIFY(again.menu.has_value());
        QCOMPARE(*again.menu, *r.menu);
        // Not a boolean: refused. Version 1 never knew it: warned and skipped.
        QVERIFY(!readMenu(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"r","label":"R","items":[{"id":"a","label":"A","busy":"yes"}]}})").menu);
        const MenuReadResult v1 = readMenu(R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"r","label":"R","items":[{"id":"a","label":"A","busy":true}]}})");
        QVERIFY(v1.menu.has_value());
        QVERIFY(!v1.menu->root.items[0].busy);
        QCOMPARE(v1.warnings.size(), std::size_t(1));

        // In the pie: dimmed, no aim by pointer or step, never chosen.
        int activated = 0;
        Callbacks cb;
        cb.activated = [&](const std::vector<std::string> &, const MenuItem &) {
            ++activated;
        };
        PieStateMachine pie({}, cb);
        pie.summon(*r.menu, {960, 540}, {0, 0, 1920, 1080}, Mode::NodeChain, false);
        const PieGeometry &g = pie.levels().front().geometry;
        QVERIFY(!g.slices[0].enabled);
        const Point onBusy = pointAt(g.center, g.slices[0].center, g.radius - 10);
        pie.pointerMoved(onBusy);
        QVERIFY(!pie.aimed());
        pie.pointerPressed(onBusy);
        pie.pointerReleased(onBusy);
        QCOMPARE(activated, 0);
        QVERIFY(pie.isOpen());
        pie.step(1);
        QCOMPARE(pie.aimed().value_or(99), 1u);
        pie.step(1);
        QCOMPARE(pie.aimed().value_or(99), 1u); // the busy slice is skipped
    }

    // What a screen reader says in place of the drawn description (format
    // version 2, additive; asked for by The Timepiece): absent says
    // `description`, empty says nothing.
    void accessibleDescription()
    {
        const MenuReadResult r = readMenu(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"s","label":"Status","items":[
            {"id":"battery","label":"Battery","description":"…","accessibleDescription":"","action":{"type":"t"}},
            {"id":"volume","label":"Volume","description":"…","accessibleDescription":"Not known yet","action":{"type":"t"}},
            {"id":"wifi","label":"Wi-Fi","description":"Home","action":{"type":"t"}}]}})");
        QVERIFY2(r.menu.has_value(), r.errors.empty() ? "" : r.errors.front().c_str());
        QVERIFY(r.warnings.empty());
        const auto &items = r.menu->root.items;
        QVERIFY(items[0].accessibleDescription.has_value());
        QCOMPARE(items[0].spokenDescription(), std::string());
        QCOMPARE(items[1].spokenDescription(), std::string("Not known yet"));
        QVERIFY(!items[2].accessibleDescription.has_value());
        QCOMPARE(items[2].spokenDescription(), std::string("Home"));
        const MenuReadResult again = readMenu(writeMenu(*r.menu));
        QVERIFY(again.menu.has_value());
        QCOMPARE(*again.menu, *r.menu); // empty and absent both survive
        QVERIFY(!readMenu(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"r","label":"R","items":[{"id":"a","label":"A","accessibleDescription":3,"action":{"type":"t"}}]}})").menu);

        // In the pie: the hub's spoken line follows it; a live update without
        // one says the new text, with one says that.
        PieStateMachine pie;
        pie.summon(*r.menu, {960, 540}, {0, 0, 1920, 1080}, Mode::NodeChain, false);
        pie.step(1); // Battery
        QCOMPARE(pie.hubDescription(), std::string("…"));
        QCOMPARE(pie.hubSpokenDescription(), std::string());
        QVERIFY(pie.setDescription({"battery"}, "80%"));
        QCOMPARE(pie.hubSpokenDescription(), std::string("80%"));
        QVERIFY(pie.setDescription({"battery"}, "…", std::string()));
        QCOMPARE(pie.hubDescription(), std::string("…"));
        QCOMPARE(pie.hubSpokenDescription(), std::string());
    }

    // A gap (format version 2): an empty slot that keeps its direction, so
    // every other slice keeps its own (rule 2.30); drawn as nothing, no aim,
    // never chosen, silent to screen readers. For edited pie layouts.
    void gapSlots()
    {
        const MenuReadResult r = readMenu(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"home","label":"Home","items":[
            {"id":"apps","label":"Apps","action":{"type":"t"}},
            {"gap":true},
            {"id":"files","label":"Files","action":{"type":"t"}},
            {"gap":true,"id":"spare"}]}})");
        QVERIFY2(r.menu.has_value(), r.errors.empty() ? "" : r.errors.front().c_str());
        QVERIFY(r.warnings.empty());
        QVERIFY(r.menu->root.items[1].gap);
        QVERIFY(r.menu->root.items[1].id.empty());
        QCOMPARE(r.menu->root.items[3].id, std::string("spare"));
        const MenuReadResult again = readMenu(writeMenu(*r.menu));
        QVERIFY(again.menu.has_value());
        QCOMPARE(*again.menu, *r.menu);
        // A gap carries nothing to run or open; the root is never one.
        for (const char *bad : {R"({"gap":true,"action":{"type":"t"}})", R"({"gap":true,"items":[{"id":"x","label":"X","action":{"type":"t"}}]})",
                                R"({"gap":true,"control":{"type":"flip"}})", R"({"gap":"yes"})"}) {
            const std::string doc = std::string(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"r","label":"R","items":[)") + bad + "]}}";
            QVERIFY2(!readMenu(doc).menu, bad);
        }
        Menu rootGap;
        rootGap.root.gap = true;
        QVERIFY(!validate(rootGap).empty());
        const MenuReadResult v1 = readMenu(R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"r","label":"R","items":[{"id":"a","label":"A","gap":true,"action":{"type":"t"}}]}})");
        QVERIFY(v1.menu.has_value());
        QVERIFY(!v1.menu->root.items[0].gap);
        QCOMPARE(v1.warnings.size(), std::size_t(1));

        // In the pie: the same directions as four ordinary slices.
        int activated = 0;
        Callbacks cb;
        cb.activated = [&](const std::vector<std::string> &, const MenuItem &) {
            ++activated;
        };
        PieStateMachine pie({}, cb);
        pie.summon(*r.menu, {960, 540}, {0, 0, 1920, 1080}, Mode::NodeChain, false);
        const PieGeometry &g = pie.levels().front().geometry;
        QCOMPARE(g.slices.size(), 4u);
        for (std::size_t i = 0; i < 4; ++i) {
            QCOMPARE(g.slices[i].center, 90.0 * double(i));
        }
        QVERIFY(!g.slices[1].enabled);
        // No aim, no choice; stepping skips it.
        const Point onGap = pointAt(g.center, g.slices[1].center, g.radius - 10);
        pie.pointerMoved(onGap);
        QVERIFY(!pie.aimed());
        pie.pointerPressed(onGap);
        pie.pointerReleased(onGap);
        QCOMPARE(activated, 0);
        QVERIFY(pie.isOpen());
        pie.step(1);
        QCOMPARE(pie.aimed().value_or(99), 0u);
        pie.step(1);
        QCOMPARE(pie.aimed().value_or(99), 2u);
        pie.step(1);
        QCOMPARE(pie.aimed().value_or(99), 0u); // the trailing gap too
    }

    // A badge (format version 2): a short mark on the slice, such as an app's
    // unread count on the history pie (plate nt-history).
    void badges()
    {
        const MenuReadResult r = readMenu(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"h","label":"History","items":[
            {"id":"messages","label":"Messages","badge":"3","action":{"type":"t"}},
            {"id":"mail","label":"Mail","badge":"99+","action":{"type":"t"}},
            {"id":"files","label":"Files","action":{"type":"t"}}]}})");
        QVERIFY2(r.menu.has_value(), r.errors.empty() ? "" : r.errors.front().c_str());
        QVERIFY(r.warnings.empty());
        QCOMPARE(r.menu->root.items[0].badge, std::string("3"));
        QCOMPARE(r.menu->root.items[1].badge, std::string("99+"));
        QVERIFY(r.menu->root.items[2].badge.empty());
        const MenuReadResult again = readMenu(writeMenu(*r.menu));
        QVERIFY(again.menu.has_value());
        QCOMPARE(*again.menu, *r.menu);
        for (const char *bad : {R"({"id":"a","label":"A","badge":"12345","action":{"type":"t"}})", R"({"id":"a","label":"A","badge":3,"action":{"type":"t"}})",
                                R"({"gap":true,"badge":"1"})"}) {
            const std::string doc = std::string(R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"r","label":"R","items":[)") + bad + "]}}";
            QVERIFY2(!readMenu(doc).menu, bad);
        }
        const MenuReadResult v1 = readMenu(R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"r","label":"R","items":[{"id":"a","label":"A","badge":"1","action":{"type":"t"}}]}})");
        QVERIFY(v1.menu.has_value());
        QVERIFY(v1.menu->root.items[0].badge.empty());
        QCOMPARE(v1.warnings.size(), std::size_t(1));
    }

    void heldFollowsThePress()
    {
        PieStateMachine pie;
        pie.summon(mixed(), centre, screen, Mode::NodeChain, false);
        QVERIFY(!pie.held());
        pie.pointerPressed(onSlice(pie, 5));
        QVERIFY(pie.held());
        pie.dismiss();
        QVERIFY(!pie.held());
    }
};

QTEST_GUILESS_MAIN(ControlsTest)
#include "controls_test.moc"
