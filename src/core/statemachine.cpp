// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "statemachine.h"

#include <algorithm>
#include <cmath>

namespace ticktock::pieengine
{

PieStateMachine::PieStateMachine(Metrics metrics, Callbacks callbacks)
    : m_metrics(metrics)
    , m_cb(std::move(callbacks))
{
}

void PieStateMachine::setCallbacks(Callbacks callbacks)
{
    m_cb = std::move(callbacks);
}

void PieStateMachine::summon(const Menu &menu, Point at, const Rect &screen, Mode mode, bool isHome, bool buttonHeld, double zoom, std::optional<Anchor> anchor)
{
    m_menu = menu;
    m_screen = screen;
    m_anchor = anchor;
    m_mode = mode;
    m_isHome = isHome;
    m_zoom = std::clamp(zoom, m_metrics.minZoom, m_metrics.maxZoom);
    m_levels.clear();
    Level root;
    root.item = &m_menu.root;
    root.openedAt = at;
    m_levels.push_back(root);
    m_levels.back().geometry = layoutFor(0, at);
    m_open = true;
    m_aimed.reset();
    m_pressed = buttonHeld;
    m_summonPress = buttonHeld;
    m_pressTarget = {Target::Kind::Hub, 0};
    m_leftHub = false;
    notify();
}

const MenuItem *PieStateMachine::aimedItem() const
{
    if (!m_open || !m_aimed || m_levels.empty()) {
        return nullptr;
    }
    return &m_levels.back().item->items[*m_aimed];
}

Point PieStateMachine::rootCenter() const
{
    return m_levels.empty() ? Point{} : m_levels.front().geometry.center;
}

std::string PieStateMachine::hubLabel() const
{
    if (const MenuItem *item = aimedItem()) {
        return item->label;
    }
    return m_levels.empty() ? std::string() : m_levels.back().item->label;
}

std::string PieStateMachine::hubDescription() const
{
    if (const MenuItem *item = aimedItem()) {
        return item->description;
    }
    return m_levels.empty() ? std::string() : m_levels.back().item->description;
}

PieGeometry PieStateMachine::layoutFor(std::size_t i, Point at) const
{
    const MenuItem &item = *m_levels[i].item;
    std::vector<bool> enabled;
    enabled.reserve(item.items.size());
    for (const MenuItem &c : item.items) {
        enabled.push_back(c.enabled);
    }
    if (m_mode == Mode::ChildRing && i > 0 && i < m_metrics.maxPieDepth) {
        // A child ring around the same hub.
        return layoutLevel(item.items.size(), enabled, at, m_screen, m_zoom, i, i, m_metrics, &m_levels.front().geometry);
    }
    return layoutLevel(item.items.size(), enabled, at, m_screen, m_zoom, i, 0, m_metrics, nullptr, i == 0 && m_anchor ? &*m_anchor : nullptr);
}

void PieStateMachine::relayout()
{
    for (std::size_t i = 0; i < m_levels.size(); ++i) {
        Point at = m_levels[i].openedAt;
        if (m_mode == Mode::NodeChain && i > 0 && !m_levels[i].placedByPointer && m_levels[i - 1].geometry.form != PieForm::List) {
            // Coming from child rings: place the level past its parent's rim
            // in the direction it was chosen (PLACEHOLDER).
            const PieGeometry &parent = m_levels[i - 1].geometry;
            const double angle = parent.slices.empty() ? 0 : parent.slices[m_levels[i].chosenFromParent].center;
            at = pointAt(parent.center, angle, parent.radius + m_metrics.commitDistance * m_zoom);
        }
        m_levels[i].geometry = layoutFor(i, at);
    }
}

PieStateMachine::Target PieStateMachine::targetAt(Point p) const
{
    if (m_levels.empty()) {
        return {};
    }
    // Node chain: parent nodes keep their drawn targets (case study p. 27,
    // guess), so going back stays possible; the newest pie takes the rest.
    if (m_mode == Mode::NodeChain) {
        for (std::size_t i = 0; i + 1 < m_levels.size(); ++i) {
            const PieGeometry &g = m_levels[i].geometry;
            if (g.form != PieForm::List && distance(g.center, p) <= m_metrics.nodeRadius * m_zoom) {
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
    case Hit::Kind::None:
        break;
    }
    return {};
}

void PieStateMachine::aim(std::optional<std::size_t> slice)
{
    if (slice && !m_levels.back().item->items[*slice].enabled) {
        slice.reset(); // A dimmed slice takes no aim (motion studies, guess).
    }
    if (slice != m_aimed) {
        m_aimed = slice;
        notify();
    }
}

void PieStateMachine::pointerMoved(Point p)
{
    if (!m_open) {
        return;
    }
    const Target t = targetAt(p);
    if (t.kind != Target::Kind::Hub) {
        m_leftHub = true;
    }
    aim(t.kind == Target::Kind::Slice ? std::optional(t.index) : std::nullopt);

    // Node chain: a stroke that carries a submenu slice past the rim and the
    // commit distance opens the submenu where the stroke is (rule 1.9).
    if (m_mode == Mode::NodeChain && m_pressed && m_aimed) {
        const PieGeometry &g = m_levels.back().geometry;
        const MenuItem &item = m_levels.back().item->items[*m_aimed];
        if (g.form != PieForm::List && item.isSubmenu() && distance(g.center, p) >= g.radius + m_metrics.commitDistance * m_zoom) {
            openSubmenu(*m_aimed, p);
        }
    }
}

void PieStateMachine::pointerPressed(Point p)
{
    if (!m_open) {
        return;
    }
    m_pressed = true;
    m_summonPress = false;
    m_pressTarget = targetAt(p);
    m_leftHub = m_pressTarget.kind != Target::Kind::Hub;
    if (m_pressTarget.kind == Target::Kind::Slice) {
        aim(m_pressTarget.index);
    }
}

void PieStateMachine::pointerReleased(Point p)
{
    if (!m_open) {
        return;
    }
    const bool wasPressed = m_pressed;
    m_pressed = false;
    Target t = targetAt(p);
    if (t.kind == Target::Kind::ParentNode) {
        if (wasPressed && m_pressTarget.kind == Target::Kind::ParentNode && m_pressTarget.index == t.index) {
            truncateTo(t.index); // Click a node to return to that level (artbook p. 19).
            return;
        }
        // A stroke that merely ends over a parent node chooses in the newest pie.
        const Hit h = hitTest(m_levels.back().geometry, p);
        t = h.kind == Hit::Kind::Slice ? Target{Target::Kind::Slice, h.slice}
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
            if (!m_summonPress) {
                home();
            }
            return;
        }
        if (m_leftHub) {
            close(CloseReason::Cancelled); // Out and back to the hub, then release (rule 1.4).
        }
        return;
    case Target::Kind::Slice:
        choose(t.index, p);
        return;
    case Target::Kind::None:
        return;
    }
}

void PieStateMachine::step(int delta)
{
    if (!m_open || delta == 0 || m_levels.back().item->items.empty()) {
        return;
    }
    const auto &items = m_levels.back().item->items;
    const auto n = int(items.size());
    int i = m_aimed ? int(*m_aimed) : (delta > 0 ? -1 : 0);
    const int dir = delta > 0 ? 1 : -1;
    for (int steps = 0; steps < std::abs(delta); ++steps) {
        for (int tries = 0; tries < n; ++tries) {
            i = ((i + dir) % n + n) % n;
            if (items[std::size_t(i)].enabled) {
                break;
            }
        }
    }
    aim(std::size_t(i));
}

void PieStateMachine::select()
{
    if (m_open && m_aimed) {
        choose(*m_aimed, std::nullopt);
    }
}

bool PieStateMachine::quickSelect(const std::string &shortcut)
{
    if (!m_open || shortcut.empty()) {
        return false;
    }
    const auto &items = m_levels.back().item->items;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i].shortcut == shortcut && items[i].enabled) {
            aim(i);
            choose(i, std::nullopt);
            return true;
        }
    }
    return false;
}

void PieStateMachine::back()
{
    if (!m_open) {
        return;
    }
    if (m_levels.size() > 1) {
        truncateTo(m_levels.size() - 2);
    } else {
        close(CloseReason::Cancelled);
    }
}

void PieStateMachine::home()
{
    if (!m_open) {
        return;
    }
    if (!m_isHome) {
        if (m_cb.homeRequested) {
            m_cb.homeRequested();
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
    const double z = std::clamp(m_zoom * std::pow(m_metrics.zoomStep, notches), m_metrics.minZoom, m_metrics.maxZoom);
    if (z == m_zoom) {
        return;
    }
    m_zoom = z;
    relayout();
    notify();
}

void PieStateMachine::setMode(Mode mode)
{
    if (mode == m_mode) {
        return;
    }
    m_mode = mode;
    if (m_open) {
        relayout();
        notify();
    }
}

void PieStateMachine::dismiss()
{
    if (m_open) {
        close(CloseReason::Dismissed);
    }
}

void PieStateMachine::choose(std::size_t slice, std::optional<Point> at)
{
    const MenuItem &item = m_levels.back().item->items[slice];
    if (!item.enabled) {
        return; // A click on a dimmed slice does nothing; the pie stays open (guess).
    }
    if (item.isSubmenu()) {
        openSubmenu(slice, at);
        return;
    }
    const std::vector<std::string> path = pathTo(slice);
    const MenuItem chosen = item; // close() may be followed by a new summon.
    if (m_cb.activated) {
        m_cb.activated(path, chosen);
    }
    close(CloseReason::Chosen);
}

void PieStateMachine::openSubmenu(std::size_t slice, std::optional<Point> at)
{
    const PieGeometry &parent = m_levels.back().geometry;
    Level next;
    next.item = &m_levels.back().item->items[slice];
    next.chosenFromParent = slice;
    if (m_mode == Mode::NodeChain) {
        // Where the stroke ended, or, from a key or a list, past the rim in
        // the slice's direction (PLACEHOLDER).
        if (at) {
            next.openedAt = *at;
            next.placedByPointer = true;
        } else if (parent.form == PieForm::List) {
            next.openedAt = {parent.center.x + parent.width, parent.center.y + parent.rowHeight * double(slice)};
        } else {
            next.openedAt = pointAt(parent.center, parent.slices[slice].center, parent.radius + m_metrics.commitDistance * m_zoom);
        }
    } else {
        next.openedAt = parent.center;
    }
    m_levels.push_back(next);
    m_levels.back().geometry = layoutFor(m_levels.size() - 1, next.openedAt);
    m_aimed.reset();
    // The stroke continues from the new hub: releasing there keeps it open.
    m_pressTarget = {Target::Kind::Hub, 0};
    m_summonPress = true;
    m_leftHub = false;
    notify();
}

void PieStateMachine::truncateTo(std::size_t level)
{
    if (level + 1 >= m_levels.size()) {
        return;
    }
    const std::size_t reopened = m_levels[level + 1].chosenFromParent;
    m_levels.resize(level + 1);
    m_aimed.reset();
    if (m_levels.back().item->items[reopened].enabled) {
        m_aimed = reopened; // The way back points at where you came from.
    }
    m_pressed = false;
    m_leftHub = false;
    notify();
}

void PieStateMachine::close(CloseReason reason)
{
    m_open = false;
    m_pressed = false;
    m_aimed.reset();
    if (m_cb.closed) {
        m_cb.closed(reason);
    }
    notify();
}

void PieStateMachine::notify()
{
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
