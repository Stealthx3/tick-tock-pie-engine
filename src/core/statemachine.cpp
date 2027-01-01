// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "statemachine.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ticktock::pieengine
{

namespace
{
bool finite(Point p)
{
    return std::isfinite(p.x) && std::isfinite(p.y);
}
double finiteOr(double v, double fallback)
{
    return std::isfinite(v) ? v : fallback;
}
/// A screen a host passed with no size or with values that are not numbers
/// (a screen going away, a compositor bug) becomes an empty rect at its
/// origin: the pie still lays out, around the summon point.
Rect sane(const Rect &r)
{
    return {finiteOr(r.x, 0), finiteOr(r.y, 0), std::max(0.0, finiteOr(r.width, 0)), std::max(0.0, finiteOr(r.height, 0))};
}
/// Whether `p` lies on what a level draws: a list's rows, or a pie's disc out
/// to its rim (a fan's and an arc's only within their span, plus the hub).
/// Hit testing reaches further (sectors run to the screen edge, rule 1.12);
/// this is the area that hides whatever lies under it.
bool covers(const PieGeometry &g, Point p)
{
    if (g.form == PieForm::List) {
        const double dx = p.x - g.center.x, dy = p.y - g.center.y;
        return dx >= 0 && dx <= g.width && dy >= 0 && dy <= listHeight(g);
    }
    const double d = distance(g.center, p);
    if (d > g.radius) {
        return false;
    }
    if (g.span >= 360 || d <= g.hubRadius) {
        return true;
    }
    const double rel = std::fmod(std::fmod(angleOf(g.center, p) - g.spanStart, 360.0) + 360.0, 360.0);
    return rel <= g.span;
}
} // namespace

PieStateMachine::PieStateMachine(Metrics metrics, Callbacks callbacks)
    : m_metrics(metrics)
    , m_cb(std::move(callbacks))
{
}

void PieStateMachine::setPixelsPerMillimetre(double pixelsPerMm)
{
    if (!std::isfinite(pixelsPerMm) || pixelsPerMm <= 0 || pixelsPerMm == m_metrics.pixelsPerMm) {
        return;
    }
    m_metrics.pixelsPerMm = pixelsPerMm;
    if (m_open) {
        relayout(); // Levels placed past a rim move with the commit distance.
        notify();
    }
}

void PieStateMachine::setCallbacks(Callbacks callbacks)
{
    m_cb = std::move(callbacks);
}

void PieStateMachine::summon(const Menu &menu, Point at, const Rect &screen, Mode mode, bool isHome, bool buttonHeld, double zoom, std::optional<Anchor> anchor, SummonForm form)
{
    ++m_summons; // a summon made from inside a callback (see choose())
    m_menu = menu;
    m_waiting.clear();
    m_pending.clear();
    m_failure = {};
    m_pulled.reset();
    // Robustness (tests/robustness_test.cpp): input that is not a number
    // never reaches the layout. A summon point that is not one opens the pie
    // in the middle of the screen; a zoom that is not one is 1.
    m_screen = sane(screen);
    if (!finite(at)) {
        at = {m_screen.x + m_screen.width / 2, m_screen.y + m_screen.height / 2};
    }
    if (anchor) {
        anchor->spanStart = finiteOr(anchor->spanStart, 0);
        anchor->deadRadius = finiteOr(anchor->deadRadius, -1);
        anchor->anchorRadius = finiteOr(anchor->anchorRadius, -1);
        anchor->target = sane(anchor->target);
    }
    m_form = form;
    m_pendingMode.reset();
    m_anchor = form == SummonForm::List ? std::nullopt : anchor; // A list opens beside `at`.
    m_mode = mode;
    m_isHome = isHome;
    m_zoom = std::clamp(finiteOr(zoom, 1.0), m_metrics.minZoom, m_metrics.maxZoom);
    m_levels.clear();
    Level root;
    root.item = &m_menu.root;
    root.openedAt = at;
    root.inPlace = opensInPlace(m_menu.root, 0);
    m_controlItem = nullptr; // an item of the menu before this one
    m_levels.push_back(root);
    m_levels.back().geometry = layoutFor(0, at);
    m_open = true;
    m_aimed.reset();
    m_refused.reset();
    m_backAimed = false;
    m_hubAimed = false;
    m_openedUnderPointer = false;
    m_hubArmed = false;
    // Opening a control resets every held press (rule 2.7).
    m_pressed = buttonHeld && !root.inPlace;
    m_summonPress = m_pressed;
    m_pressTarget = {Target::Kind::Hub, 0};
    m_pointerTarget = m_pressTarget;
    m_leftHub = false;
    // Moved to fit on screen, the pie opens away from a pointer resting at
    // `at`, which then lies on a slice: nothing is aimed until it moves (the
    // maintainer, 2026-12-25). A hollow ring moved off its content likewise,
    // with the pointer resting somewhere on that content. A pie centred on the
    // pointer, a ring around its content, a fan the host placed, a list beside
    // the pointer and a finger's summon are as before.
    m_restingAt.reset();
    m_restsOnContent = false;
    if (m_pointerRests && m_form != SummonForm::List) {
        const Point placed = m_levels.back().geometry.center;
        if (!m_anchor) {
            m_restingAt = distance(placed, at) > restSlop() ? std::optional(at) : std::nullopt;
        } else if (m_anchor->hollow) {
            const Rect &t = m_anchor->target;
            m_restsOnContent = distance(placed, {t.x + t.width / 2, t.y + t.height / 2}) > restSlop();
        }
    }
    adoptControlZoom();
    notify();
}

const MenuItem *PieStateMachine::aimedItem() const
{
    if (!m_open || !m_aimed || m_levels.empty()) {
        return nullptr;
    }
    return &m_levels.back().item->items[*m_aimed];
}

const MenuItem *PieStateMachine::hubItem() const
{
    if (!m_failure.text.empty()) {
        // What did not work, wherever the aim was when that was known.
        if (const MenuItem *item = const_cast<PieStateMachine *>(this)->itemAt(m_failure.path)) {
            return item;
        }
    }
    if (const MenuItem *item = aimedItem()) {
        return item;
    }
    return refusedItem();
}

const MenuItem *PieStateMachine::refusedItem() const
{
    const auto r = refused();
    return r && !m_levels.empty() && *r < m_levels.back().item->items.size() ? &m_levels.back().item->items[*r] : nullptr;
}

void PieStateMachine::refuse(std::size_t slice)
{
    if (controlActive() || !m_pending.empty() || m_levels.back().item->items[slice].gap) {
        return; // a control has no hub text of ours; a gap is nothing at all
    }
    clearFailure();
    m_aimed.reset();
    m_backAimed = false;
    m_hubAimed = false;
    m_refused = slice;
    const auto summons = m_summons;
    notify();
    if (m_cb.refused && m_open && summons == m_summons) {
        m_cb.refused(slice);
    }
}

void PieStateMachine::forgetRefused()
{
    if (clearRefused()) {
        notify();
    }
}

bool PieStateMachine::clearRefused()
{
    if (!m_refused) {
        return false;
    }
    m_refused.reset();
    return true;
}

Point PieStateMachine::rootCenter() const
{
    return m_levels.empty() ? Point{} : m_levels.front().geometry.center;
}

std::string PieStateMachine::hubLabel() const
{
    if (backAimed() && m_levels.size() > 1) {
        return m_levels[m_levels.size() - 2].item->label; // where Back goes
    }
    if (const MenuItem *item = hubItem()) {
        return item->label;
    }
    return m_levels.empty() ? std::string() : m_levels.back().item->label;
}

std::string PieStateMachine::hubSpokenDescription() const
{
    if (backAimed()) {
        return {};
    }
    if (!m_failure.text.empty()) {
        return m_failure.text;
    }
    if (const MenuItem *item = hubItem()) {
        return item->spokenDescription();
    }
    return m_levels.empty() ? std::string() : m_levels.back().item->spokenDescription();
}

std::string PieStateMachine::hubDescription() const
{
    if (backAimed()) {
        return {};
    }
    if (!m_failure.text.empty()) {
        return m_failure.text;
    }
    if (const MenuItem *item = hubItem()) {
        return item->description;
    }
    return m_levels.empty() ? std::string() : m_levels.back().item->description;
}

PieGeometry PieStateMachine::inPlaceAt(std::size_t i, Point at, double zoom, std::size_t slices, const std::vector<bool> &enabled, const std::optional<Room> &room) const
{
    const PieForm form = m_levels[i].item->isSubmenu() ? PieForm::Reel : PieForm::Control;
    PieGeometry g = layoutInPlace(form, slices, enabled, at, m_screen, zoom, m_metrics, room);
    // In the place of an anchored pie (the Timepiece's Move, a reel of
    // ten): clear of the host's widget and band like a submenu beside it
    // (LW-70; timepiece#136): its rim and overhang off the widget's
    // circle and the host's rect, the shortest clear way, on screen.
    // A hollow ring's content is no widget to keep off: what opens from the
    // ring takes the ring's place.
    if (m_anchor && !m_anchor->hollow && m_levels[0].geometry.form != PieForm::List) {
        const Point c = besideAnchor(g.center, room ? room->most() * zoom : g.radius + m_metrics.rimOverhang * zoom);
        if (c.x != g.center.x || c.y != g.center.y) {
            g = layoutInPlace(form, slices, enabled, c, m_screen, zoom, m_metrics, room);
        }
    }
    return g;
}

PieGeometry PieStateMachine::layoutFor(std::size_t i, Point at) const
{
    PieGeometry g = layoutUnspaced(i, at);
    if (g.form == PieForm::List) {
        spaceList(g, i);
    }
    return g;
}

void PieStateMachine::spaceList(PieGeometry &g, std::size_t i) const
{
    // Rule 2.42: the themed list's first level has a header naming the
    // target; a separator is a short row of its own before its item, in any
    // list. Neither aims anything.
    const MenuItem &item = *m_levels[i].item;
    g.headerHeight = m_form == SummonForm::List && i == 0 && !item.label.empty() ? m_metrics.listHeaderHeight * m_zoom : 0;
    g.rowTops.clear();
    double top = g.headerHeight;
    for (std::size_t row = 0; row < g.slices.size() && row < item.items.size(); ++row) {
        const MenuItem &c = item.items[row];
        if (row > 0 && c.startsSeparator()) {
            top += m_metrics.listSeparatorHeight * m_zoom;
        }
        g.rowTops.push_back(top);
        top += g.rowHeight;
    }
    // Still on screen, as layoutLevel() keeps the rows: moved up only as
    // far as the bottom needs, never above the top.
    const double bottom = m_screen.y + m_screen.height;
    if (g.center.y + top > bottom) {
        g.center.y = std::max(m_screen.y, bottom - top);
    }
}

PieGeometry PieStateMachine::layoutUnspaced(std::size_t i, Point at) const
{
    const MenuItem &item = *m_levels[i].item;
    std::vector<bool> enabled;
    enabled.reserve(item.items.size());
    for (const MenuItem &c : item.items) {
        enabled.push_back(c.enabled && choosable(c));
    }
    if (m_levels[i].inPlace) {
        return inPlaceAt(i, at, m_zoom, item.items.size(), enabled);
    }
    if (m_form == SummonForm::List) {
        return layoutListFormLevel(i, at, enabled);
    }
    const std::size_t base = baseOf(i);
    const auto besideSlice = [&] {
        // A plain list, which opens beside its parent's slice, not as an
        // arc (audit PE-03). Its nearest corner on the rim in the slice's
        // direction, the rest away from the pie.
        const PieGeometry &from = m_levels[i - 1].geometry;
        const SliceGeometry *s = sliceFor(from, m_levels[i].chosenFromParent);
        const double dir = s ? s->center : 90;
        const Point rim = pointAt(from.center, dir, from.radius);
        const double width = m_metrics.listWidth * m_zoom;
        const double height = m_metrics.listRowHeight * m_zoom * double(item.items.size());
        const Point corner{rim.x >= from.center.x ? rim.x : rim.x - width, rim.y >= from.center.y ? rim.y : rim.y - height};
        return layoutLevel(item.items.size(), enabled, corner, m_screen, m_zoom, m_metrics.maxPieDepth, 0, m_metrics);
    };
    if (m_mode == Mode::ChildRing && m_ringsKeepOnScreen && i > base && i >= m_metrics.maxPieDepth && m_levels[i - 1].geometry.form != PieForm::List) {
        // Too deep for a ring: the list opens beside its slice, and not over
        // the hub, where the rings' center is.
        return besideSlice();
    }
    if (m_mode == Mode::ChildRing && i > base && i < m_metrics.maxPieDepth) {
        // A child ring around the same hub, as a short arc outside the slice
        // it came from (decided 2026-12-04).
        if (m_ringsKeepOnScreen && m_levels[i - 1].geometry.form == PieForm::List) {
            // Under a list there is no ring to go round: a list beside its row.
            return layoutLevel(item.items.size(), enabled, at, m_screen, m_zoom, m_metrics.maxPieDepth, 0, m_metrics);
        }
        PieGeometry ring = layoutLevel(item.items.size(), enabled, at, m_screen, m_zoom, i, i - base, m_metrics, &m_levels[base].geometry);
        if (ring.form == PieForm::List) {
            return besideSlice(); // More than eight with no controls to draw a reel.
        }
        const PieGeometry &from = m_levels[i - 1].geometry;
        const std::size_t chosen = m_levels[i].chosenFromParent;
        if (const SliceGeometry *s = sliceFor(from, chosen)) {
            shapeAsArc(ring, s->center, m_levels[base].geometry, m_metrics);
            // Near an edge the arc turns until it and what is drawn past it
            // fit on screen.
            const double reach = m_metrics.rimOverhang * m_zoom;
            if (!fitArcOnScreen(ring, m_levels[base].geometry, m_screen, reach) && m_ringsKeepOnScreen
                && !narrowArcToScreen(ring, m_levels[base].geometry, m_screen, reach, s->center, m_metrics)) {
                return besideSlice(); // No room for it in any direction.
            }
        }
        return ring;
    }
    const Anchor *anchor = i == 0 && m_anchor ? &*m_anchor : nullptr;
    if (i >= 1 && m_anchor && !m_anchor->hollow && m_mode == Mode::NodeChain && !m_levels[i - 1].inPlace && i < m_metrics.maxPieDepth
        && m_levels[0].geometry.form != PieForm::List) {
        at = besideAnchor(at, (m_metrics.radius + m_metrics.rimOverhang) * m_zoom);
    }
    PieGeometry g = layoutLevel(item.items.size(), enabled, at, m_screen, m_zoom, i, 0, m_metrics, nullptr, anchor);
    // A fan in its own order (tick-tock-themes' layouts per form): the form
    // is known only now, from where the pie opens or from the host's anchor.
    if (g.form == PieForm::EdgeFan || g.form == PieForm::CornerFan) {
        if (const auto order = slotOrder(item, g.form == PieForm::CornerFan)) {
            std::vector<bool> slotEnabled;
            for (const auto &slot : *order) {
                slotEnabled.push_back(slot && enabled[*slot]);
            }
            PieGeometry arranged = layoutLevel(order->size(), slotEnabled, at, m_screen, m_zoom, i, 0, m_metrics, nullptr, anchor);
            if (arranged.form == g.form) { // More slots could make it a list: then as given.
                arrangeSlices(arranged, *order);
                g = std::move(arranged);
            }
        }
    }
    // A child pie in a node chain: its slices stay even (2026-12-13). The
    // Back slice (decided 2026-12-01, 31) and the offset of a slice pointing
    // back (32) are both off for now (Metrics::backSlice, offsetBack).
    const Level *parent = i > 0 ? &m_levels[i - 1] : nullptr;
    if (m_mode == Mode::NodeChain && parent && !parent->inPlace && parent->geometry.form != PieForm::List) {
        const double back = angleOf(g.center, parent->geometry.center);
        if (m_metrics.backSlice) {
            addBackSlice(g, back);
        } else if (m_metrics.offsetBack) {
            offsetFromBack(g, back, m_metrics);
        }
    }
    return g;
}

PieGeometry PieStateMachine::layoutListFormLevel(std::size_t i, Point at, const std::vector<bool> &enabled) const
{
    // The List form (rule 2.41): every level a list, placed as a classic menu
    // is (interpretation; the design documents do not draw it). The first list
    // opens just right of and below the summon point, so a held summon press
    // starts outside it and a release there chooses nothing. Where the right
    // has no room it opens on the pointer's left; where the bottom has none
    // it moves up only as far as it must, as a classic context menu does,
    // never flipped whole above the pointer (the integration's live check,
    // 2026-12-10: Dolphin's list sat at y 84 for a click at y 500 when it
    // fitted from y 352). The pointer stays outside it: left or right of it.
    // A submenu opens beside its row, on the left of its parent where the
    // right has no room. layoutLevel() then keeps the list on screen.
    const std::size_t count = m_levels[i].item->items.size();
    const double width = m_metrics.listWidth * m_zoom;
    const double height = m_metrics.listRowHeight * m_zoom * double(count);
    const double right = m_screen.x + m_screen.width;
    const double bottom = m_screen.y + m_screen.height;
    Point origin;
    if (i == 0 || m_levels[i - 1].geometry.form != PieForm::List) {
        constexpr double clear = 1; // The pointer's pixel stays outside.
        origin = {at.x + clear, at.y + clear};
        if (origin.x + width > right) {
            origin.x = at.x - clear - width;
        }
        if (origin.y + height > bottom) {
            origin.y = std::max(m_screen.y, bottom - height);
        }
    } else {
        const PieGeometry &parent = m_levels[i - 1].geometry;
        const std::size_t row = m_levels[i].chosenFromParent;
        origin = {parent.center.x + parent.width, parent.center.y + rowTop(parent, row)};
        if (origin.x + width > right) {
            origin.x = parent.center.x - width;
        }
    }
    // A depth of maxPieDepth makes layoutLevel() lay out a list (rule 2.23).
    return layoutLevel(count, enabled, origin, m_screen, m_zoom, m_metrics.maxPieDepth, 0, m_metrics);
}

void PieStateMachine::relayout()
{
    for (std::size_t i = 0; i < m_levels.size(); ++i) {
        Point at = m_levels[i].openedAt;
        if (i > 0 && (m_levels[i].inPlace || m_levels[i - 1].inPlace)) {
            at = m_levels[i - 1].geometry.center; // In the place of the pie it replaced.
        } else if (m_mode == Mode::NodeChain && i > 0 && !m_levels[i].placedByPointer && m_levels[i - 1].geometry.form != PieForm::List) {
            // Coming from child rings: place the level past its parent's rim
            // in the direction it was chosen (PLACEHOLDER).
            const PieGeometry &parent = m_levels[i - 1].geometry;
            const SliceGeometry *from = sliceFor(parent, m_levels[i].chosenFromParent);
            const double angle = from ? from->center : 0;
            at = pointAt(parent.center, angle, parent.radius + m_metrics.commitDistancePx());
        }
        m_levels[i].geometry = layoutFor(i, at);
        rotateGeometry(m_levels[i].geometry, m_levels[i].rotation); // a pull under way keeps its turn
    }
}

PieStateMachine::Target PieStateMachine::targetAt(Point p) const
{
    if (m_levels.empty()) {
        return {};
    }
    // Node chain: parent nodes keep their drawn targets (case study p. 27,
    // guess), so going back stays possible; the newest pie takes the rest.
    // Where the newest level is drawn over a node (a submenu pushed back
    // against a screen edge, a zoom, a list in a deep chain), the newest
    // level wins: a node under it is not a target there.
    if (m_mode == Mode::NodeChain && !covers(m_levels.back().geometry, p)) {
        for (std::size_t i = 0; i + 1 < m_levels.size(); ++i) {
            if (isNode(i) && distance(nodePosition(i), p) <= m_metrics.nodeRadius * m_zoom) {
                return {Target::Kind::ParentNode, i};
            }
        }
    }
    const Hit h = hitTest(m_levels.back().geometry, p);
    switch (h.kind) {
    case Hit::Kind::Hub:
        return {Target::Kind::Hub, 0};
    case Hit::Kind::Slice:
        return {Target::Kind::Slice, h.slice};
    case Hit::Kind::Back:
        return {Target::Kind::Back, h.slice};
    case Hit::Kind::None:
        break;
    }
    return {};
}

void PieStateMachine::aim(std::optional<std::size_t> slice)
{
    if (slice && !(m_levels.back().item->items[*slice].enabled && choosable(m_levels.back().item->items[*slice]))) {
        slice.reset(); // A dimmed slice takes no aim (motion studies, guess).
    }
    if (slice != m_aimed || m_backAimed) {
        clearFailure();
        m_aimed = slice;
        m_backAimed = false;
        notify();
    }
}

void PieStateMachine::aimBack()
{
    if (!m_backAimed) {
        clearFailure();
        m_aimed.reset();
        m_backAimed = true;
        notify();
    }
}

void PieStateMachine::pointerMoved(Point p)
{
    // A position that is not a number says nothing about where the pointer
    // is: ignore it (it would aim at an undefined slice).
    if (!m_open || controlActive() || !finite(p)) {
        return;
    }
    if (std::exchange(m_restsOnContent, false) && onContent(p)) {
        // The first report of a pointer on the content the ring was moved
        // off: where it rests (aimWaitsForMotion()).
        m_restingAt = p;
        return;
    }
    if (m_restingAt) {
        if (distance(p, *m_restingAt) <= restSlop()) {
            return; // still resting where the pie was summoned (aimWaitsForMotion())
        }
        m_restingAt.reset();
    }
    const Target t = targetAt(p);
    const bool stayed = t == std::exchange(m_pointerTarget, t);
    if (m_refused) {
        // No hand holds a pointer still: what the hub says stays until
        // another place is aimed at.
        if (stayed) {
            return;
        }
        clearRefused();
        notify();
    }
    if (t.kind != Target::Kind::Hub) {
        m_leftHub = true;
    }
    if (t.kind == Target::Kind::Back) {
        aimBack();
    } else {
        aim(t.kind == Target::Kind::Slice ? std::optional(t.index) : std::nullopt);
    }
    // A hub that leads home reads "Home" while the pointer is over it.
    const PieGeometry &g = m_levels.back().geometry;
    const bool leadsHome = m_isHome ? (m_levels.size() > 1 || hubLeadsBack()) : m_homeAvailable;
    // A level opens with the pointer often already in its hub (a fan from the
    // Timepiece's band, a submenu at the stroke's end): the hub offers home
    // only once the pointer has left it since (the Timepiece's walk; rule
    // 1.12: releasing in the hub without aiming leaves the pie open).
    if (t.kind != Target::Kind::Hub) {
        m_openedUnderPointer = false;
        m_hubArmed = true;
    }
    const bool hubAimed = m_hubArmed && t.kind == Target::Kind::Hub && leadsHome && (!g.hollow || distance(g.center, p) <= g.homeDotRadius);
    if (hubAimed != m_hubAimed) {
        m_hubAimed = hubAimed;
        notify();
    }

    // Movement only aims (the maintainer's pie navigation rule, 2026-12-01):
    // nothing is selected, run or opened until the activate input (a click,
    // Enter) or the release of a held activate. A stroke no longer opens a
    // submenu by crossing the rim (rule 1.9 and decision 9, overridden).
}

void PieStateMachine::pointerPressed(Point p)
{
    if (!m_open || controlActive() || !finite(p)) {
        return;
    }
    m_restingAt.reset(); // a press is input wherever it is
    m_restsOnContent = false;
    m_pressTarget = targetAt(p);
    m_pointerTarget = m_pressTarget;
    if (m_refused && m_pressTarget != Target{Target::Kind::Slice, *m_refused}) {
        clearRefused(); // the same slice again: its words stay
        notify();
    }
    m_pressed = true;
    m_summonPress = false;
    m_leftHub = m_pressTarget.kind != Target::Kind::Hub;
    if (m_pressTarget.kind == Target::Kind::Slice) {
        aim(m_pressTarget.index);
    } else if (m_pressTarget.kind == Target::Kind::Back) {
        aimBack();
    }
    notify(); // held() changed
}

void PieStateMachine::pointerReleased(Point p)
{
    if (!m_open || controlActive()) {
        return;
    }
    const bool wasPressed = m_pressed;
    m_pressed = false;
    if (wasPressed) {
        notify(); // held() changed
    }
    if (!finite(p)) {
        // The press ends (no stuck button), but nothing is chosen where the
        // pointer cannot be known.
        m_summonPress = false;
        return;
    }
    if (m_summonPress && ((m_restingAt && distance(p, *m_restingAt) <= restSlop()) || (m_restsOnContent && onContent(p)))) {
        // A held summon let go where it began, the pie moved away to fit:
        // nothing was aimed, so nothing is chosen and the pie stays open.
        m_summonPress = false;
        return;
    }
    Target t = targetAt(p);
    if (t.kind == Target::Kind::ParentNode) {
        if (wasPressed && m_pressTarget.kind == Target::Kind::ParentNode && m_pressTarget.index == t.index) {
            truncateTo(t.index); // Click a node to return to that level (artbook p. 19).
            return;
        }
        // A stroke that merely ends over a parent node chooses in the newest pie.
        const Hit h = hitTest(m_levels.back().geometry, p);
        t = h.kind == Hit::Kind::Slice ? Target{Target::Kind::Slice, h.slice}
            : h.kind == Hit::Kind::Back ? Target{Target::Kind::Back, h.slice}
            : (h.kind == Hit::Kind::Hub ? Target{Target::Kind::Hub, 0} : Target{});
    }
    switch (t.kind) {
    case Target::Kind::ParentNode:
        return;
    case Target::Kind::Hub:
        if (!wasPressed) {
            return;
        }
        if (m_pressTarget.kind == Target::Kind::Hub && !m_leftHub) {
            // A press that started in the hub and never left it is a deliberate
            // click. A summon press released here leaves the pie open instead.
            // In a hollow ring only the dot in the middle leads home (rule
            // 2.32); the rest of the opening is the content, so a click there
            // leaves the pie open.
            const PieGeometry &g = m_levels.back().geometry;
            // Nor is the second press of a double-click on the slice that
            // opened this level under the pointer.
            if (!m_summonPress && !m_openedUnderPointer && (!g.hollow || distance(g.center, p) <= g.homeDotRadius)) {
                home();
            }
            return;
        }
        if (m_leftHub) {
            close(CloseReason::Cancelled); // Out and back to the hub, then release (rule 1.4).
        }
        return;
    case Target::Kind::Slice: {
        if (!wasPressed) {
            return; // A release with no press or held summon before it selects nothing.
        }
        // A click starts and ends on the slice; anything else is the release
        // of a held activate (single stroke).
        const bool click = !m_summonPress && m_pressTarget.kind == Target::Kind::Slice && m_pressTarget.index == t.index;
        choose(t.index, p, !click);
        return;
    }
    case Target::Kind::Back:
        // A click on the Back slice, or a stroke that ends on it, goes back
        // to the previous node (decided 2026-12-01).
        if (wasPressed) {
            back();
        }
        return;
    case Target::Kind::None:
        return;
    }
}

void PieStateMachine::pointerCancelled()
{
    if (!m_open) {
        return;
    }
    const bool wasPressed = m_pressed;
    m_pressed = false;
    m_summonPress = false;
    m_pressTarget = {};
    m_leftHub = false;
    if (wasPressed) {
        notify(); // held() changed
    }
}

void PieStateMachine::step(int delta)
{
    if (clearRefused()) {
        notify();
    }
    if (!m_open || delta == 0 || controlActive() || m_levels.back().item->items.empty()) {
        return;
    }
    // In the order the slots are drawn: a fan may show its items in its own
    // order (slotOrder()); lists, reels and controls in item order.
    const auto &items = m_levels.back().item->items;
    std::vector<std::size_t> slots;
    for (const SliceGeometry &sl : m_levels.back().geometry.slices) {
        if (sl.index < items.size()) {
            slots.push_back(sl.index);
        }
    }
    if (slots.empty()) {
        for (std::size_t k = 0; k < items.size(); ++k) {
            slots.push_back(k);
        }
    }
    const auto n = int(slots.size());
    int i = delta > 0 ? -1 : 0;
    if (m_aimed) {
        const auto at = std::find(slots.begin(), slots.end(), *m_aimed);
        i = at == slots.end() ? i : int(at - slots.begin());
    }
    const int dir = delta > 0 ? 1 : -1;
    // After the first step the aim is on an enabled slot and every further
    // step cycles through the enabled ones, so a huge delta (a Q_INVOKABLE)
    // reduces to at most one round; INT_MIN has no std::abs (audit PE-11).
    const auto enabledSlots = std::count_if(slots.begin(), slots.end(), [&](std::size_t k) {
        return items[k].enabled && choosable(items[k]);
    });
    const long long magnitude = delta > 0 ? (long long)delta : -(long long)delta;
    const long long count = enabledSlots > 0 ? 1 + (magnitude - 1) % enabledSlots : 1;
    for (long long steps = 0; steps < count; ++steps) {
        for (int tries = 0; tries < n; ++tries) {
            i = ((i + dir) % n + n) % n;
            const MenuItem &it = items[slots[std::size_t(i)]];
            if (it.enabled && choosable(it)) {
                break;
            }
        }
    }
    aim(slots[std::size_t(i)]);
}

void PieStateMachine::select()
{
    if (m_open && m_backAimed && !controlActive()) {
        back();
    } else if (m_open && m_aimed && !controlActive()) {
        choose(*m_aimed, std::nullopt, false);
    }
}

bool PieStateMachine::quickSelect(const std::string &shortcut)
{
    if (!m_open || shortcut.empty() || controlActive() || !m_pending.empty()) {
        return false;
    }
    const auto &items = m_levels.back().item->items;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const PieGeometry &g = m_levels.back().geometry;
        const bool onPie = g.form == PieForm::Reel || g.form == PieForm::Control || sliceFor(g, i); // not on this form's pie: no
        if (!onPie || items[i].shortcut != shortcut) {
            continue;
        }
        if (items[i].enabled && choosable(items[i])) {
            clearRefused();
            aim(i);
            choose(i, std::nullopt, false);
            return true;
        }
        refuse(i); // the key is seen to have landed (audit LW-51)
        return false;
    }
    return quickSelectInside(shortcut);
}

bool PieStateMachine::quickSelectInside(const std::string &shortcut)
{
    // Further in: a shortcut the app's menu has works from the first ring,
    // whatever category its slice is in (rules 1.11, 2.34; the maintainer,
    // 2026-12-18). The nearest level first, and slices in order: what More
    // repeats comes last.
    struct Found {
        const MenuItem *item;
        std::vector<std::string> path;
        std::size_t first; ///< The slice of this level it is in.
    };
    std::vector<Found> level;
    const auto &items = m_levels.back().item->items;
    const PieGeometry &g = m_levels.back().geometry;
    const bool all = g.form == PieForm::Reel || g.form == PieForm::List;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i].isSubmenu() && items[i].enabled && (all || sliceFor(g, i))) {
            level.push_back({&items[i], pathTo(i), i});
        }
    }
    while (!level.empty()) {
        std::vector<Found> next;
        for (const Found &at : level) {
            for (const MenuItem &item : at.item->items) {
                std::vector<std::string> path = at.path;
                path.push_back(item.id);
                if (item.isSubmenu()) {
                    if (item.enabled) {
                        next.push_back({&item, path, at.first});
                    }
                    continue;
                }
                if (item.shortcut != shortcut || !item.enabled || !choosable(item) || item.gap) {
                    continue;
                }
                clearRefused();
                if (item.control.type == ControlType::Pull) {
                    aim(at.first); // destructive: only the pull runs it (rule 2.14)
                } else if (item.isFlip() || item.control.type == ControlType::None) {
                    clearFailure();
                    run(item, path, false);
                } else {
                    continue; // a control opens in its pie's place, which is not open
                }
                return true;
            }
        }
        level = std::move(next);
    }
    return false;
}

void PieStateMachine::back()
{
    if (clearRefused()) {
        notify();
    }
    if (!m_open) {
        return;
    }
    endPull();
    if (m_levels.size() > 1) {
        truncateTo(m_levels.size() - 2);
    } else {
        close(CloseReason::Cancelled);
    }
}

void PieStateMachine::home()
{
    if (clearRefused()) {
        notify();
    }
    if (!m_open) {
        return;
    }
    if (!m_isHome) {
        if (m_homeAvailable && m_cb.homeRequested) {
            m_cb.homeRequested();
        }
        return;
    }
    if (hubLeadsBack()) {
        if (m_cb.backRequested) {
            m_cb.backRequested();
        }
        return;
    }
    if (m_levels.size() > 1) {
        truncateTo(0);
    }
}

void PieStateMachine::zoomBy(int notches)
{
    if (!m_open || notches == 0) {
        return;
    }
    if (m_separateControlZoom && controlActive()) {
        const double z = std::clamp(m_controlZoom * std::pow(m_metrics.zoomStep, notches), m_metrics.minZoom, m_metrics.maxZoom);
        if (z != m_controlZoom) { // at a limit a control never zoomed stays so
            setControlZoom(z);
        }
        return;
    }
    setZoom(m_zoom * std::pow(m_metrics.zoomStep, notches));
}

void PieStateMachine::setSeparateControlZoom(bool separate)
{
    if (separate == m_separateControlZoom) {
        return;
    }
    m_separateControlZoom = separate;
    if (!separate) {
        for (Level &level : m_levels) {
            level.ownZoom.reset();
        }
    }
    adoptControlZoom();
    updateControl();
}

void PieStateMachine::setControlZoom(std::optional<double> zoom)
{
    if (!m_separateControlZoom || !controlActive() || (zoom && !std::isfinite(*zoom))) {
        return;
    }
    m_levels.back().ownZoom = zoom ? std::optional<double>(std::clamp(*zoom, m_metrics.minZoom, m_metrics.maxZoom)) : std::nullopt;
    updateControl();
}

void PieStateMachine::setControlRoom(std::optional<Room> room)
{
    if (!controlActive()) {
        return;
    }
    if (room) {
        for (double *side : {&room->left, &room->top, &room->right, &room->bottom}) {
            if (!std::isfinite(*side)) {
                return;
            }
            *side = std::max(*side, m_metrics.radius);
        }
    }
    m_levels.back().room = room;
    updateControl();
}

void PieStateMachine::adoptControlZoom()
{
    if (!m_separateControlZoom || !controlActive() || !m_cb.controlZoomFor) {
        return;
    }
    Level &level = m_levels.back();
    const std::optional<double> z = m_cb.controlZoomFor(*level.item, level.ownZoom);
    level.ownZoom = z && std::isfinite(*z) ? std::optional<double>(std::clamp(*z, m_metrics.minZoom, m_metrics.maxZoom)) : std::nullopt;
}

void PieStateMachine::updateControl()
{
    double zoom = m_zoom;
    PieGeometry g;
    const MenuItem *item = openControl();
    if (item) {
        const std::size_t i = m_levels.size() - 1;
        zoom = m_levels[i].ownZoom.value_or(m_zoom);
        g = inPlaceAt(i, i > 0 ? m_levels[i - 1].geometry.center : m_levels[i].openedAt, zoom, 0, {}, m_levels[i].room);
    }
    const bool same = item == m_controlItem && zoom == m_controlZoom && g.form == m_controlGeometry.form && g.center.x == m_controlGeometry.center.x
        && g.center.y == m_controlGeometry.center.y && g.radius == m_controlGeometry.radius && g.hubRadius == m_controlGeometry.hubRadius;
    if (same) {
        return;
    }
    m_controlItem = item;
    m_controlZoom = zoom;
    m_controlGeometry = std::move(g);
    if (m_cb.controlGeometryChanged) {
        m_cb.controlGeometryChanged();
    }
}

void PieStateMachine::setZoom(double zoom)
{
    if (!m_open || !std::isfinite(zoom)) {
        return;
    }
    const double z = std::clamp(zoom, m_metrics.minZoom, m_metrics.maxZoom);
    if (z == m_zoom) {
        return;
    }
    m_zoom = z;
    if (m_pendingMode) { // a zoom re-lays out anyway: in the latest input's mode
        m_mode = *m_pendingMode;
        m_pendingMode.reset();
    }
    relayout();
    notify();
}

void PieStateMachine::setMode(Mode mode)
{
    m_pendingMode.reset();
    if (mode == m_mode) {
        return;
    }
    if (m_open) {
        m_pendingMode = mode; // see the header: never under a moving pointer
        return;
    }
    m_mode = mode;
}

void PieStateMachine::setRingsKeepOnScreen(bool keep)
{
    m_ringsKeepOnScreen = keep;
}

bool PieStateMachine::applyPendingMode()
{
    if (!m_pendingMode) {
        return false;
    }
    m_mode = *m_pendingMode;
    m_pendingMode.reset();
    if (m_open) {
        relayout();
    }
    return true;
}

void PieStateMachine::dismiss()
{
    if (m_open) {
        close(CloseReason::Dismissed);
    }
}

void PieStateMachine::swapOut()
{
    if (m_open) {
        close(CloseReason::Swap);
    }
}

void PieStateMachine::choose(std::size_t slice, std::optional<Point> at, bool stroke)
{
    const MenuItem &item = m_levels.back().item->items[slice];
    if (!item.enabled || !choosable(item)) {
        // Nothing runs and the pie stays open, but the hub says why (the
        // maintainer, 2026-12-16).
        refuse(slice);
        return;
    }
    if (!m_pending.empty()) {
        return; // An action is under way (Action::stays): one at a time.
    }
    clearFailure();
    if (item.control.type == ControlType::Pull) {
        // A click, a stroke that ends on it, Enter or its shortcut aims a pull
        // slice but never runs it: only the pull past the rim to its notch
        // does (rule 2.14; case study p. 27, interpretation). See confirmPull().
        aim(slice);
        return;
    }
    if (item.isFlip()) {
        run(item, pathTo(slice), stroke);
        return;
    }
    if (opensInPlace(item, m_levels.size())) {
        openInPlace(slice);
        return;
    }
    if (item.isSubmenu()) {
        openSubmenu(slice, at);
        return;
    }
    run(item, pathTo(slice), stroke);
}

void PieStateMachine::run(const MenuItem &item, const std::vector<std::string> &path, bool stroke)
{
    if (item.isFlip()) {
        // The slice is a switch: a click or a key flips it and the pie stays
        // open; a stroke that ends on it flips it and closes (rule 2.26).
        auto &flip = const_cast<MenuItem &>(item); // m_menu is ours; levels point into it.
        flip.checked = !flip.checked;
        const MenuItem flipped = flip;
        const auto summons = m_summons;
        if (m_cb.toggled) {
            m_cb.toggled(path, flipped, flipped.checked);
        }
        if (summons != m_summons || !m_open) {
            return; // the host summoned another pie, or closed this one, from its callback
        }
        if (stroke) {
            close(CloseReason::Chosen);
        } else {
            notify();
        }
        return;
    }
    const MenuItem chosen = item; // close() may be followed by a new summon.
    const auto summons = m_summons;
    if (chosen.action.stays) {
        m_pending = path; // before the callback, which may say done() already
    }
    if (m_cb.activated) {
        m_cb.activated(path, chosen);
    }
    // Not when the host summoned another pie from its callback (audit PE-04),
    // nor when it already closed this one there, by swapOut() or dismiss():
    // one closed() per pie (F-04).
    if (summons != m_summons || !m_open) {
        return;
    }
    if (chosen.action.stays) {
        notify(); // the slice shows pressed until done()
    } else {
        close(CloseReason::Chosen);
    }
}

void PieStateMachine::openSubmenu(std::size_t slice, std::optional<Point> at)
{
    applyPendingMode(); // the path in the new mode, then this level in it
    const PieGeometry &parent = m_levels.back().geometry;
    Level next;
    next.item = &m_levels.back().item->items[slice];
    next.chosenFromParent = slice;
    if (m_levels.back().inPlace) {
        // Chosen from a reel: in the reel's place (rule 2.7, interpretation).
        next.openedAt = parent.center;
    } else if (m_mode == Mode::NodeChain) {
        // Where the stroke ended, or, from a key or a list, past the rim in
        // the slice's direction (PLACEHOLDER).
        if (at) {
            next.openedAt = *at; // the parent's node makes room (nodePosition())
            next.placedByPointer = true;
        } else if (parent.form == PieForm::List) {
            next.openedAt = {parent.center.x + parent.width, parent.center.y + rowTop(parent, slice)};
        } else {
            const SliceGeometry *from = sliceFor(parent, slice);
            next.openedAt = pointAt(parent.center, from ? from->center : 0, parent.radius + m_metrics.commitDistancePx());
        }
    } else if (parent.form == PieForm::List) {
        // Child rings reach no further than the third level; below it a list
        // opens beside its row, as in a node chain, not on its parent's
        // corner where it would cover the parent whole.
        next.openedAt = {parent.center.x + parent.width, parent.center.y + rowTop(parent, slice)};
    } else {
        next.openedAt = parent.center;
    }
    m_levels.push_back(next);
    const std::size_t i = m_levels.size() - 1;
    m_levels.back().geometry = layoutFor(i, next.openedAt);
    m_aimed.reset();
    m_refused.reset();
    m_backAimed = false;
    m_hubAimed = false;
    m_openedUnderPointer = next.placedByPointer;
    m_hubArmed = false;
    // The stroke continues from the new hub: releasing there keeps it open.
    m_pressTarget = {Target::Kind::Hub, 0};
    m_summonPress = true;
    m_leftHub = false;
    notify();
}

void PieStateMachine::openInPlace(std::size_t slice)
{
    Level next;
    next.item = &m_levels.back().item->items[slice];
    next.chosenFromParent = slice;
    next.inPlace = true;
    next.openedAt = m_levels.back().geometry.center;
    m_levels.push_back(next);
    m_levels.back().geometry = layoutFor(m_levels.size() - 1, next.openedAt);
    m_aimed.reset();
    m_refused.reset();
    m_backAimed = false;
    m_hubAimed = false;
    m_openedUnderPointer = false;
    m_hubArmed = false;
    adoptControlZoom();
    // Opening a control resets every held button, stroke or press (rule 2.7).
    m_pressed = false;
    m_summonPress = false;
    m_pressTarget = {};
    m_leftHub = false;
    notify();
}

Point PieStateMachine::besideAnchor(Point at, double reach) const
{
    // A submenu of a pie anchored on a host widget (The Timepiece's clock and
    // band, rule 4.2) opens as a whole pie on screen and clear of the widget,
    // never squeezed into a fan against the edge the host sits on, where the
    // host's band covers it (audit LW-70). Its rim and what is drawn past it
    // (rim overhang) stay inside the screen, a
    // margin clear of the widget's circle and of the host's rect if it gave
    // one; of the points that do, the nearest to where it would open.
    const PieGeometry &root = m_levels[0].geometry;
    const double margin = m_metrics.hubEdgeMargin;
    const double left = m_screen.x, top = m_screen.y, right = m_screen.x + m_screen.width, bottom = m_screen.y + m_screen.height;
    const auto inside = [&](Point p) {
        return Point{std::clamp(p.x, left + reach, std::max(left + reach, right - reach)), std::clamp(p.y, top + reach, std::max(top + reach, bottom - reach))};
    };
    const double widget = std::max(root.anchorRadius, root.hubRadius);
    const double away = widget + reach + margin;
    const Rect host = m_anchor ? m_anchor->hostRect : Rect{};
    const bool hasHost = host.width > 0 && host.height > 0;
    const auto clear = [&](Point c) {
        if (c.x < left + reach - 1e-9 || c.x > right - reach + 1e-9 || c.y < top + reach - 1e-9 || c.y > bottom - reach + 1e-9) {
            return false;
        }
        if (distance(c, root.center) < away - 1e-9) {
            return false;
        }
        if (hasHost) {
            const double dx = std::max({host.x - c.x, 0.0, c.x - (host.x + host.width)});
            const double dy = std::max({host.y - c.y, 0.0, c.y - (host.y + host.height)});
            if (std::hypot(dx, dy) < reach + margin - 1e-9) {
                return false;
            }
        }
        return true;
    };
    if (clear(inside(at))) {
        return inside(at);
    }
    // Rings of growing distance around where it would open; the first ring
    // with a clear point gives the nearest one.
    const double far = std::hypot(m_screen.width, m_screen.height);
    for (double d = 2; d <= far; d += 2) {
        std::optional<Point> best;
        for (int k = 0; k < 360; ++k) {
            const Point c = inside(pointAt(at, double(k), d));
            if (clear(c) && (!best || distance(c, at) < distance(*best, at))) {
                best = c;
            }
        }
        if (best) {
            return *best;
        }
    }
    // Nowhere is clear (a screen too small for the pie): away from the
    // widget along the way it opened, as far as the screen allows.
    Point c = inside(at);
    if (distance(c, root.center) < away) {
        c = inside(pointAt(root.center, angleOf(root.center, c), away));
    }
    return c;
}

Point PieStateMachine::nodePosition(std::size_t level) const
{
    const Point own = m_levels[level].geometry.center;
    if (m_mode != Mode::NodeChain || !isNode(level)) {
        return own;
    }
    // A pie anchored on a host's widget: the widget stands for the node, and
    // its submenus keep clear of it (besideAnchor()).
    if (level == 0 && m_anchor && !m_anchor->hollow) {
        return own;
    }
    const PieGeometry &front = m_levels.back().geometry;
    if (front.form == PieForm::List) {
        return own; // the list's rows win over a node under it (targetAt())
    }
    const double node = m_metrics.nodeRadius * m_zoom;
    const double rim = front.radius + m_metrics.rimOverhang * m_zoom;
    // Nearest the newest level first: each node keeps off the ones before it.
    std::vector<Point> placed;
    Point at = own;
    for (std::size_t i = m_levels.size() - 1; i-- > level;) {
        at = m_levels[i].geometry.center;
        if (!isNode(i)) {
            continue;
        }
        const auto free = [&](Point p, double clear) {
            if (distance(p, front.center) < clear - 1e-6) {
                return false;
            }
            return std::none_of(placed.begin(), placed.end(), [&](Point other) {
                return distance(p, other) < 2 * node - 1e-6;
            });
        };
        const auto onScreen = [&](Point p) {
            return p.x >= m_screen.x + node && p.x <= m_screen.x + m_screen.width - node && p.y >= m_screen.y + node
                && p.y <= m_screen.y + m_screen.height - node;
        };
        const bool host = i == 0 && m_anchor && !m_anchor->hollow;
        if (!host && !free(at, rim + node)) {
            // Beside the newest level, as near as can be to the side the node
            // is on: a node's width off the rim, round it, then further out.
            const double back = distance(at, front.center) > 1 ? angleOf(front.center, at) : 180;
            const double beside = front.radius + 2 * node;
            for (int ring = 0; ring < 3; ++ring) {
                std::optional<Point> found;
                for (int step = 0; step <= 36 && !found; ++step) {
                    for (const int side : {1, -1}) {
                        const Point p = pointAt(front.center, back + side * step * 5, beside + ring * 2 * node);
                        if (onScreen(p) && free(p, rim)) {
                            found = p;
                            break;
                        }
                    }
                }
                if (found) {
                    at = *found;
                    break;
                }
            }
        }
        placed.push_back(at);
    }
    return at;
}

bool PieStateMachine::opensInPlace(const MenuItem &item, std::size_t depth) const
{
    if (!m_controlsAvailable) {
        return false;
    }
    switch (item.control.type) {
    case ControlType::Dial:
    case ControlType::DetentDial:
    case ControlType::ColorWheel:
    case ControlType::HubPad:
    case ControlType::Reel:
    case ControlType::Music:
    case ControlType::Calendar:
        return true;
    case ControlType::Flip:
    case ControlType::Pull:
    case ControlType::Unknown:
        return false;
    case ControlType::None:
        break;
    }
    // More than eight items: an A to Z reel instead of a pie (rule 2.21), down
    // to the third level; below it, a list (rule 2.23). The List form keeps
    // them lists (rule 2.41).
    return m_form != SummonForm::List && item.isSubmenu() && depth < m_metrics.maxPieDepth && item.items.size() > m_metrics.maxSlices;
}

bool PieStateMachine::choosable(const MenuItem &item) const
{
    if (item.gap) {
        return false; // An empty slot: no aim, never chosen.
    }
    if (item.busy) {
        return false; // Still loading: shown dimmed, with a spinner.
    }
    switch (item.control.type) {
    case ControlType::Pull:
        // Aimable where a control host can pull it (choose() never runs it);
        // dimmed otherwise, so a destructive action never runs on a plain click.
    case ControlType::Dial:
    case ControlType::DetentDial:
    case ControlType::ColorWheel:
    case ControlType::HubPad:
    case ControlType::Music:
    case ControlType::Calendar:
        return m_controlsAvailable; // Nothing can draw it otherwise.
    case ControlType::Unknown:
        return false; // Nobody knows what choosing it would do.
    case ControlType::Reel:
    case ControlType::Flip:
    case ControlType::None:
        break;
    }
    return true;
}

bool PieStateMachine::isNode(std::size_t level) const
{
    // A level drawn as a node of a chain: not a list, not in place, and not
    // replaced by a control or reel opened in its place.
    return level + 1 < m_levels.size() && !m_levels[level].inPlace && !m_levels[level + 1].inPlace
        && m_levels[level].geometry.form != PieForm::List;
}

std::size_t PieStateMachine::baseOf(std::size_t level) const
{
    // Child rings grow around the nearest pie that is not a ring itself: the
    // root, or a pie opened in the place of a reel.
    for (std::size_t i = level; i > 0; --i) {
        if (m_levels[i].inPlace || m_levels[i - 1].inPlace) {
            return i;
        }
    }
    return 0;
}

bool PieStateMachine::controlActive() const
{
    return m_open && !m_levels.empty() && m_levels.back().inPlace;
}

void PieStateMachine::setControlsAvailable(bool available)
{
    if (available == m_controlsAvailable) {
        return;
    }
    m_controlsAvailable = available;
    if (m_open) {
        relayout();
        notify();
    }
}

void PieStateMachine::setPointerRests(bool rests)
{
    m_pointerRests = rests;
}

bool PieStateMachine::onContent(Point p) const
{
    if (!m_anchor) {
        return false;
    }
    const Rect &t = m_anchor->target;
    const double slop = restSlop();
    return p.x >= t.x - slop && p.x <= t.x + t.width + slop && p.y >= t.y - slop && p.y <= t.y + t.height + slop;
}

void PieStateMachine::setHomeAvailable(bool available)
{
    if (available == m_homeAvailable) {
        return;
    }
    m_homeAvailable = available;
    if (!available && m_hubAimed && !m_isHome) {
        m_hubAimed = false;
        notify();
    }
}

void PieStateMachine::chooseItem(std::size_t index)
{
    if (!m_open || m_levels.empty() || index >= m_levels.back().item->items.size()) {
        return;
    }
    aim(index);
    choose(index, std::nullopt, false);
}

bool PieStateMachine::confirmPull(std::size_t index)
{
    if (!m_open || m_levels.empty() || controlActive() || index >= m_levels.back().item->items.size()) {
        return false;
    }
    const MenuItem &item = m_levels.back().item->items[index];
    if (item.control.type != ControlType::Pull || !item.enabled || !choosable(item) || !m_pending.empty()) {
        return false;
    }
    aim(index);
    const std::vector<std::string> path = pathTo(index);
    const MenuItem chosen = item; // close() may be followed by a new summon.
    const auto summons = m_summons;
    if (m_cb.activated) {
        m_cb.activated(path, chosen);
    }
    // Not when the host summoned another pie from its callback (audit PE-04),
    // nor when it already closed this one there, by swapOut() or dismiss():
    // one closed() per pie (F-04).
    if (summons == m_summons && m_open) {
        close(CloseReason::Chosen);
    }
    return true;
}

bool PieStateMachine::setPullAngle(std::size_t index, double angle)
{
    if (!m_open || m_levels.empty() || !m_controlsAvailable || !std::isfinite(angle)) {
        return false;
    }
    Level &level = m_levels.back();
    if (level.inPlace || index >= level.item->items.size()) {
        return false;
    }
    const MenuItem &item = level.item->items[index];
    if (item.control.type != ControlType::Pull || !item.enabled) {
        return false;
    }
    const PieForm form = level.geometry.form;
    if (form == PieForm::List || form == PieForm::Reel || form == PieForm::Control) {
        return false;
    }
    const SliceGeometry *slice = sliceFor(level.geometry, index);
    if (!slice) {
        return false;
    }
    // The slice's own direction is its drawn one less the turn already made.
    m_pulled = index;
    const double own = slice->center - level.rotation;
    const double rotation = std::remainder(angle - own, 360.0);
    if (rotation != level.rotation) {
        rotateGeometry(level.geometry, rotation - level.rotation);
        level.rotation = rotation;
        notify();
    }
    return true;
}

void PieStateMachine::endPull()
{
    bool turned = false;
    for (Level &level : m_levels) {
        if (level.rotation != 0) {
            rotateGeometry(level.geometry, -level.rotation);
            level.rotation = 0;
            turned = true;
        }
    }
    m_pulled.reset();
    if (turned) {
        notify();
    }
}

void PieStateMachine::done(const std::string &error)
{
    if (!m_open) {
        return;
    }
    if (error.empty()) {
        close(CloseReason::Chosen);
    } else if (!m_pending.empty()) {
        m_failure = {std::exchange(m_pending, {}), error};
        m_refused.reset();
        m_hubAimed = false;
        notify();
    }
}

void PieStateMachine::clearFailure()
{
    m_failure = {}; // whoever calls it notifies, or has nothing to
}

MenuItem *PieStateMachine::itemAt(const std::vector<std::string> &path)
{
    return itemUnder(&m_menu.root, path, 0);
}

MenuItem *PieStateMachine::itemUnder(MenuItem *item, const std::vector<std::string> &path, std::size_t skip)
{
    for (std::size_t i = skip; i < path.size(); ++i) {
        auto it = std::find_if(item->items.begin(), item->items.end(), [&](const MenuItem &c) {
            return c.id == path[i];
        });
        if (it == item->items.end()) {
            return nullptr;
        }
        item = &*it;
    }
    return item;
}

// ---- One slice changed in place ----

MenuItem *PieStateMachine::waitingAt(const std::vector<std::string> &path)
{
    for (Waiting &w : m_waiting) {
        if (w.path.size() <= path.size() && std::equal(w.path.begin(), w.path.end(), path.begin())) {
            if (MenuItem *item = itemUnder(&w.item, path, w.path.size())) {
                return item;
            }
        }
    }
    return nullptr;
}

bool PieStateMachine::inUse(const MenuItem *item) const
{
    // Opened from: the levels point into its items.
    for (const Level &level : m_levels) {
        if (level.item == item) {
            return true;
        }
    }
    if (item->control.type != ControlType::Pull || m_levels.empty()) {
        return false;
    }
    const auto &items = m_levels.back().item->items;
    const auto is = [&](const std::optional<std::size_t> &slice) {
        return slice && *slice < items.size() && &items[*slice] == item;
    };
    return is(m_pulled) || (m_pressed && is(m_aimed));
}

void PieStateMachine::replaceItem(MenuItem *at, const MenuItem &item)
{
    *at = item;
    const bool usable = at->enabled && choosable(*at);
    const auto &items = m_levels.back().item->items;
    if (m_aimed && &items[*m_aimed] == at && !usable) {
        m_aimed.reset(); // A dimmed slice takes no aim.
    }
    if (m_refused && *m_refused < items.size() && &items[*m_refused] == at && usable) {
        m_refused.reset();
    }
    relayout(); // The levels' slices carry their enabled state.
    if (m_cb.itemReplaced) {
        m_cb.itemReplaced();
    }
}

bool PieStateMachine::placeWaiting()
{
    if (!m_open) {
        m_waiting.clear();
        return false;
    }
    bool placed = false;
    for (std::size_t i = 0; i < m_waiting.size();) {
        MenuItem *at = itemAt(m_waiting[i].path);
        if (at && inUse(at)) {
            ++i;
            continue;
        }
        const MenuItem item = std::move(m_waiting[i].item);
        m_waiting.erase(m_waiting.begin() + std::ptrdiff_t(i));
        if (at) { // else replaced away with what it was in
            replaceItem(at, item);
            placed = true;
        }
    }
    return placed;
}

void PieStateMachine::settleItems()
{
    if (placeWaiting()) {
        notify();
    }
}

bool PieStateMachine::setItem(const std::vector<std::string> &path, const MenuItem &item)
{
    MenuItem *at = m_open && !path.empty() ? itemAt(path) : nullptr;
    if (!at || item.id != path.back()) {
        return false;
    }
    std::erase_if(m_waiting, [&path](const Waiting &w) {
        return w.path == path; // the newest one counts
    });
    if (inUse(at)) {
        m_waiting.push_back({path, item});
        return true;
    }
    if (!(*at == item)) {
        replaceItem(at, item);
        notify();
    }
    return true;
}

bool PieStateMachine::setEnabled(const std::vector<std::string> &path, bool enabled)
{
    MenuItem *item = path.empty() ? nullptr : itemAt(path);
    if (!item) {
        return false;
    }
    if (MenuItem *waiting = waitingAt(path)) {
        waiting->enabled = enabled;
    }
    if (item->enabled != enabled) {
        item->enabled = enabled;
        if (m_open) {
            if (!enabled && m_aimed && &m_levels.back().item->items[*m_aimed] == item) {
                m_aimed.reset(); // A dimmed slice takes no aim.
            }
            relayout(); // The levels' slices carry their enabled state.
        }
        notify();
    }
    return true;
}

std::vector<PieStateMachine::DimmedLevel> PieStateMachine::dimmedLevels() const
{
    std::vector<DimmedLevel> out;
    if (m_menu.root.items.empty()) {
        return out; // Nothing summoned yet.
    }
    std::vector<std::string> path;
    const auto walk = [&](const auto &self, const MenuItem &level) -> void {
        DimmedLevel d;
        d.path = path;
        for (const MenuItem &c : level.items) {
            if (!c.gap && (!c.enabled || (!c.busy && !choosable(c)))) {
                d.ids.push_back(c.id);
                d.reasons.push_back(c.description);
            }
        }
        out.push_back(std::move(d));
        for (const MenuItem &c : level.items) {
            if (!c.items.empty()) {
                path.push_back(c.id);
                self(self, c);
                path.pop_back();
            }
        }
    };
    walk(walk, m_menu.root);
    return out;
}

bool PieStateMachine::setChecked(const std::vector<std::string> &path, bool checked)
{
    MenuItem *item = itemAt(path);
    if (!item) {
        return false;
    }
    if (item->gap || (!item->isFlip() && item->control.type != ControlType::None)) {
        return false;
    }
    if (MenuItem *waiting = waitingAt(path); waiting && !waiting->gap && (waiting->isFlip() || !waiting->isControl())) {
        waiting->checked = checked;
    }
    if (item->checked != checked) {
        item->checked = checked;
        notify();
    }
    return true;
}

bool PieStateMachine::setDescription(const std::vector<std::string> &path, const std::string &description, std::optional<std::string> accessibleDescription)
{
    MenuItem *item = itemAt(path);
    if (!item) {
        return false;
    }
    if (MenuItem *waiting = waitingAt(path)) {
        waiting->description = description;
        waiting->accessibleDescription = accessibleDescription;
    }
    if (item->description != description || item->accessibleDescription != accessibleDescription) {
        item->description = description;
        item->accessibleDescription = std::move(accessibleDescription);
        notify();
    }
    return true;
}

std::size_t PieStateMachine::checkedCount() const
{
    if (m_levels.empty()) {
        return 0;
    }
    const auto &items = m_levels.back().item->items;
    return std::size_t(std::count_if(items.begin(), items.end(), [](const MenuItem &c) {
        return c.isFlip() && c.checked;
    }));
}

bool PieStateMachine::onlyFlipSlices() const
{
    if (!hasFlipSlices()) {
        return false;
    }
    const auto &items = m_levels.back().item->items;
    return std::all_of(items.begin(), items.end(), [](const MenuItem &c) {
        return c.isFlip() || c.gap;
    });
}

bool PieStateMachine::hasFlipSlices() const
{
    if (m_levels.empty()) {
        return false;
    }
    const auto &items = m_levels.back().item->items;
    return std::any_of(items.begin(), items.end(), [](const MenuItem &c) {
        return c.isFlip();
    });
}

void PieStateMachine::truncateTo(std::size_t level)
{
    if (level + 1 >= m_levels.size()) {
        return;
    }
    const std::size_t reopened = m_levels[level + 1].chosenFromParent;
    m_levels.resize(level + 1);
    clearFailure();
    m_aimed.reset(); // an index of the level just closed
    m_pulled.reset();
    placeWaiting();
    applyPendingMode();
    m_aimed.reset();
    m_refused.reset();
    m_backAimed = false;
    m_hubAimed = false;
    m_openedUnderPointer = false;
    m_hubArmed = false;
    // Back from a control restores the pie it replaced, aimed at the control's
    // slice (rule 2.7); from a submenu, aimed at where you came from.
    if (m_levels.back().item->items[reopened].enabled && choosable(m_levels.back().item->items[reopened])) {
        m_aimed = reopened; // The way back points at where you came from.
    }
    adoptControlZoom(); // Back to a reel: its zoom may have changed elsewhere
    m_pressed = false;
    m_leftHub = false;
    notify();
}

void PieStateMachine::setBackTarget(const std::string &target)
{
    if (target != m_backTarget) {
        m_backTarget = target;
        notify();
    }
}

void PieStateMachine::close(CloseReason reason)
{
    m_open = false;
    m_waiting.clear();
    m_pending.clear();
    m_failure = {};
    m_pulled.reset();
    for (Level &level : m_levels) { // a pull's turn ends with the pie
        rotateGeometry(level.geometry, -level.rotation);
        level.rotation = 0;
    }
    applyPendingMode(); // mode() reads the latest input's for the next summon
    m_backTarget.clear(); // a later summon never inherits it
    m_pressed = false;
    m_aimed.reset();
    m_refused.reset();
    m_backAimed = false;
    m_hubAimed = false;
    m_openedUnderPointer = false;
    m_hubArmed = false;
    if (m_cb.closed) {
        m_cb.closed(reason);
    }
    notify();
}

void PieStateMachine::notify()
{
    updateControl(); // first: what changed() announces is already in place
    if (m_cb.changed) {
        m_cb.changed();
    }
}

std::vector<std::string> PieStateMachine::pathTo(std::size_t slice) const
{
    std::vector<std::string> path;
    for (std::size_t i = 1; i < m_levels.size(); ++i) {
        path.push_back(m_levels[i].item->id);
    }
    path.push_back(m_levels.back().item->items[slice].id);
    return path;
}

} // namespace ticktock::pieengine
