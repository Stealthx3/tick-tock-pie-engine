// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "geometry.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>

namespace ticktock::pieengine
{

namespace
{
constexpr double degToRad = std::numbers::pi / 180.0;

double norm(double a)
{
    a = std::fmod(a, 360.0);
    return a < 0 ? a + 360.0 : a;
}

void placeOnScreen(PieGeometry &g, Point at, const Rect &screen, double zoom, const Metrics &m);
void assignSlices(PieGeometry &g, std::size_t count, const std::function<bool(std::size_t)> &isEnabled);

// Smallest angular distance between two directions.
double gap(double a, double b)
{
    const double d = std::fabs(norm(a) - norm(b));
    return std::min(d, 360.0 - d);
}
} // namespace

double angleOf(Point from, Point to)
{
    return norm(std::atan2(to.x - from.x, from.y - to.y) / degToRad);
}

double distance(Point a, Point b)
{
    return std::hypot(b.x - a.x, b.y - a.y);
}

Point pointAt(Point origin, double angle, double dist)
{
    return {origin.x + dist * std::sin(angle * degToRad), origin.y - dist * std::cos(angle * degToRad)};
}

PieGeometry layoutLevel(std::size_t count,
                        const std::vector<bool> &enabled,
                        Point at,
                        const Rect &screen,
                        double zoom,
                        std::size_t depth,
                        std::size_t ring,
                        const Metrics &m,
                        const PieGeometry *surrounds,
                        const Anchor *anchor)
{
    PieGeometry g;
    g.hubRadius = m.hubRadius * zoom;
    const auto isEnabled = [&](std::size_t i) {
        return enabled.empty() || (i < enabled.size() && enabled[i]);
    };

    // Below the third level, and for more than eight items, a list.
    if (depth >= m.maxPieDepth || count > m.maxSlices) {
        g.form = PieForm::List;
        g.rowHeight = m.listRowHeight * zoom;
        g.width = m.listWidth * zoom;
        const double height = g.rowHeight * double(count);
        g.center = {std::clamp(at.x, screen.x, std::max(screen.x, screen.x + screen.width - g.width)),
                    std::clamp(at.y, screen.y, std::max(screen.y, screen.y + screen.height - height))};
        for (std::size_t i = 0; i < count; ++i) {
            g.slices.push_back({i, 0, 0, 0, isEnabled(i)});
        }
        return g;
    }

    const bool hollow = anchor && ring == 0 && anchor->hollow && anchor->form == PieForm::Full;
    if (hollow) {
        // Rule 2.32: centered on the content, a rim a quarter of the radius
        // deep, the rest open; wider only when the content needs it.
        const Rect &t = anchor->target;
        const double depth = m.radius * m.hollowRimDepth * zoom;
        const double opening = std::max(m.radius * zoom - depth, std::hypot(t.width, t.height) / 2 + m.hollowGap * zoom);
        g.form = PieForm::Full;
        g.center = {t.x + t.width / 2, t.y + t.height / 2};
        // A ring that would run off the screen shifts until it fits, even
        // though it no longer centres on its content (decided 2026-12-01 for
        // the top edge; every edge alike, interpretation). A ring wider than
        // the screen keeps its top-left inside.
        // It keeps what a look draws past its rim on screen, and no more: not
        // a pull's room to its notch, which pushed the ring far off its
        // content (2026-12-16; pullNotchReachableInOneDirection).
        const double r = opening + depth + m.rimOverhang * zoom;
        const double left = screen.x, top = screen.y, right = screen.x + screen.width, bottom = screen.y + screen.height;
        g.center = {std::clamp(g.center.x, left + r, std::max(left + r, right - r)), std::clamp(g.center.y, top + r, std::max(top + r, bottom - r))};
        g.hollow = true;
        g.hubless = anchor->hubless;
        g.hubRadius = opening;
        g.innerRadius = opening;
        g.radius = opening + depth;
        g.homeDotRadius = m.homeDotRadius * zoom;
        assignSlices(g, count, isEnabled);
        return g;
    }
    const bool anchored = anchor && ring == 0 && (anchor->form == PieForm::EdgeFan || anchor->form == PieForm::CornerFan);
    if (anchored && anchor->deadRadius >= 0) {
        g.hubRadius = anchor->deadRadius * zoom;
    }
    const bool underWidget = anchored && anchor->anchorRadius >= 0;
    if (underWidget) {
        g.hubRadius = anchor->anchorRadius;
        g.anchorRadius = anchor->anchorRadius;
    }
    if (ring > 0 && surrounds && surrounds->form != PieForm::List) {
        // A ring around a hubless fan keeps its dead zone and its plate.
        g.hubRadius = surrounds->hubRadius;
        g.hubless = surrounds->hubless;
        g.hollow = surrounds->hollow;
        g.homeDotRadius = surrounds->homeDotRadius;
        g.anchorRadius = surrounds->anchorRadius;
    }
    // Child rings sit just outside the ring inside them, a small gap apart
    // (as plates p. 20 and desktop-1 draw them).
    const double outward = ring == 0 ? 0 : m.childRingGap + (m.ringWidth + m.childRingGap) * double(ring - 1);
    g.innerRadius = ring == 0 ? g.hubRadius : (m.radius + outward) * zoom;
    g.radius = ring == 0 ? m.radius * zoom : g.innerRadius + m.ringWidth * zoom;
    if (underWidget) {
        // Slices from the apex (or the widget's edge), and at least half a
        // band of them past the widget.
        g.innerRadius = anchor->slicesUnderAnchor ? 0 : g.hubRadius;
        g.radius = std::max(g.radius, g.hubRadius + 0.5 * (m.radius - m.hubRadius) * zoom);
    }
    if (ring > 0 && surrounds && (surrounds->hollow || surrounds->anchorRadius > 0)) {
        // Child rings around a hollow ring, or a fan around a host widget,
        // start at its rim, which may be wider.
        g.innerRadius = surrounds->radius + outward * zoom;
        g.radius = g.innerRadius + m.ringWidth * zoom;
    }

    if (ring > 0 && surrounds && surrounds->form != PieForm::List) {
        g.center = surrounds->center;
        g.form = surrounds->form;
        g.spanStart = surrounds->spanStart;
        g.span = surrounds->span;
    } else if (anchored) {
        g.center = at;
        g.form = anchor->form;
        g.span = anchor->form == PieForm::CornerFan ? 90 : 180;
        g.spanStart = norm(anchor->spanStart);
        g.hubless = anchor->hubless;
    } else {
        placeOnScreen(g, at, screen, zoom, m);
    }
    assignSlices(g, count, isEnabled);
    return g;
}

double nodeLabelAngle(const std::vector<double> &links)
{
    const auto clearance = [&](double a) {
        double least = 180;
        for (double l : links) {
            if (std::isfinite(l)) {
                least = std::min(least, gap(a, l));
            }
        }
        return least;
    };
    if (clearance(180) >= 60) {
        return 180;
    }
    double best = 180;
    double bestClear = clearance(180);
    for (int k = 0; k < 24; ++k) {
        const double a = 15.0 * k;
        const double c = clearance(a);
        if (c > bestClear + 1e-9 || (std::fabs(c - bestClear) <= 1e-9 && gap(a, 180) < gap(best, 180))) {
            best = a;
            bestClear = c;
        }
    }
    return best;
}

PieGeometry layoutInPlace(PieForm form, std::size_t count, const std::vector<bool> &enabled, Point at, const Rect &screen, double zoom, const Metrics &m, const std::optional<Room> &room)
{
    PieGeometry g;
    g.form = form;
    g.hubRadius = m.hubRadius * zoom;
    g.innerRadius = g.hubRadius;
    g.radius = m.radius * zoom;
    const double r = m.radius + m.rimOverhang; // what the control draws past its rim too (audit LW-29)
    const Room need = room.value_or(Room{r, r, r, r});
    const double left = screen.x, top = screen.y, right = screen.x + screen.width, bottom = screen.y + screen.height;
    const double l = left + need.left * zoom, t = top + need.top * zoom;
    g.center = {std::clamp(at.x, l, std::max(l, right - need.right * zoom)), std::clamp(at.y, t, std::max(t, bottom - need.bottom * zoom))};
    for (std::size_t i = 0; i < count; ++i) {
        g.slices.push_back({i, 0, 0, 0, enabled.empty() || (i < enabled.size() && enabled[i])});
    }
    return g;
}

namespace
{
void placeOnScreen(PieGeometry &g, Point at, const Rect &screen, double zoom, const Metrics &m)
{
    // The hub always stays whole on screen, a margin clear of the edge so
    // its drawn ring is never cut (audit XC-1, LW-29).
    const double left = screen.x, top = screen.y, right = screen.x + screen.width, bottom = screen.y + screen.height;
    const double keep = g.hubRadius + m.hubEdgeMargin;
    g.center = {std::clamp(at.x, left + keep, std::max(left + keep, right - keep)),
                std::clamp(at.y, top + keep, std::max(top + keep, bottom - keep))};

    // Too close to an edge for the whole pie, with what a look draws past
    // its rim: a fan facing into the screen (rule 1.6). A pull's room to its
    // notch is not needed toward every edge any more: during a pull the ring
    // turns the pulled slice toward the pointer (decision 17 refined,
    // 2026-12-10), so the notch only needs room in one direction (below).
    const double reach = (m.radius + m.rimOverhang) * zoom;
    const bool nearL = g.center.x - left < reach, nearR = right - g.center.x < reach;
    const bool nearT = g.center.y - top < reach, nearB = bottom - g.center.y < reach;
    const int nearCount = int(nearL) + int(nearR) + int(nearT) + int(nearB);

    if (nearCount >= 2 && (nearL != nearR) && (nearT != nearB)) {
        // A corner: a quarter fan into the screen, its apex in the screen's
        // corner so both straight edges lie flush with the screen's edges
        // (the maintainer's decision on XC-1, 2026-12-08). The hub stays, cut
        // to the quarter on screen; its text goes inside that quarter
        // (hubTextBox()).
        g.form = PieForm::CornerFan;
        g.span = 90;
        // The quarter that opens into the screen, clockwise.
        if (nearT && nearL) {
            g.spanStart = 90; // right to down
            g.center = {left, top};
        } else if (nearT && nearR) {
            g.spanStart = 180; // down to left
            g.center = {right, top};
        } else if (nearB && nearR) {
            g.spanStart = 270; // left to up
            g.center = {right, bottom};
        } else {
            g.spanStart = 0; // up to right
            g.center = {left, bottom};
        }
    } else if (nearCount >= 1 && !(nearL && nearR) && !(nearT && nearB)) {
        // One edge: a half circle facing into the screen. PLACEHOLDER: the
        // first slice starts the clockwise sweep (rule 1.6 keeps the order).
        g.form = PieForm::EdgeFan;
        g.span = 180;
        if (nearB) {
            g.spanStart = 270; // left, up, right
        } else if (nearT) {
            g.spanStart = 90; // right, down, left
        } else if (nearL) {
            g.spanStart = 0; // up, right, down
        } else {
            g.spanStart = 180; // down, left, up
        }
    }

    // A pull's notch (tick-tock-controls: 150 px past the rim at zoom 1)
    // stays reachable in at least one direction: the screen corner farthest
    // from the centre is at least half the screen's diagonal away, which holds
    // all of it up to zoom 2.5 on any screen of 1280 x 800 or more; above that
    // tick-tock-controls brings the notch in to that corner (geometry_test's
    // pullNotchReachableInOneDirection).
}

void assignSlices(PieGeometry &g, std::size_t count, const std::function<bool(std::size_t)> &isEnabled)
{
    if (count == 0) {
        return;
    }
    const double width = g.span / double(count);
    for (std::size_t i = 0; i < count; ++i) {
        SliceGeometry s;
        s.index = i;
        s.enabled = isEnabled(i);
        if (g.form == PieForm::Full) {
            // Slice 0 points straight up; sectors are centered on their direction.
            s.center = norm(width * double(i));
            s.from = s.center - width / 2;
            s.to = s.center + width / 2;
        } else {
            s.from = g.spanStart + width * double(i);
            s.to = s.from + width;
            s.center = norm(s.from + width / 2);
        }
        g.slices.push_back(s);
    }
}
} // namespace

void addBackSlice(PieGeometry &g, double backAngle)
{
    if (g.form != PieForm::Full || g.hollow || !std::isfinite(backAngle)) {
        return;
    }
    const std::size_t n = g.slices.size();
    const double width = 360.0 / double(n + 1);
    const auto apart = [](double a, double b) {
        const double d = std::fmod(std::fabs(a - b), 360.0);
        return std::min(d, 360.0 - d);
    };
    // Item `first` takes the sector right after Back, clockwise; the rest
    // follow in order. Pick the `first` that moves the items least.
    std::size_t best = 0;
    double bestMove = std::numeric_limits<double>::infinity();
    for (std::size_t first = 0; first < n; ++first) {
        double move = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const double at = backAngle + width * double((i + n - first) % n + 1);
            move += apart(at, 360.0 / double(n) * double(i));
        }
        if (move < bestMove - 1e-9) {
            bestMove = move;
            best = first;
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        SliceGeometry &s = g.slices[i];
        s.center = norm(backAngle + width * double((i + n - best) % n + 1));
        s.from = s.center - width / 2;
        s.to = s.center + width / 2;
    }
    g.hasBack = true;
    g.back = {n, 0, 0, norm(backAngle), true};
    g.back.from = g.back.center - width / 2;
    g.back.to = g.back.center + width / 2;
}

void offsetFromBack(PieGeometry &g, double backAngle, const Metrics &m)
{
    const std::size_t n = g.slices.size();
    if (g.form != PieForm::Full || g.hollow || n < 2 || !std::isfinite(backAngle)) {
        return;
    }
    const double width = 360.0 / double(n);
    const double floor = std::max(0.0, m.minSliceArc);
    for (std::size_t k = 0; k < n; ++k) {
        SliceGeometry &s = g.slices[k];
        const double off = std::remainder(backAngle - s.center, 360.0);
        if (std::fabs(off) >= width / 4) {
            continue;
        }
        // A boundary goes at the back direction, and the slice keeps the
        // larger of its two parts (audit LW-69: a parent off the grid left
        // the Timepiece's Detailed 27 degrees wide). Should that part still
        // be under the floor, it takes the rest from the neighbour on its far
        // side while that one stays at the floor too. Deltas, not absolute
        // angles, so a slice that wraps past 360 keeps its own frame.
        SliceGeometry &before = g.slices[(k + n - 1) % n];
        SliceGeometry &after = g.slices[(k + 1) % n];
        const double back = s.center + off;
        if (off > 0) {
            // Back lies clockwise of the centre: keep from..back.
            const double larger = back - s.from;
            const double room = std::max(0.0, (before.to - before.from) - floor);
            const double kept = larger + std::min(std::max(0.0, floor - larger), room);
            const double newFrom = back - kept;
            before.to += newFrom - s.from;
            s.from = newFrom;
            after.from += back - s.to;
            s.to = back;
        } else {
            // Back lies counterclockwise (or on the centre): keep back..to.
            const double larger = s.to - back;
            const double room = std::max(0.0, (after.to - after.from) - floor);
            const double kept = larger + std::min(std::max(0.0, floor - larger), room);
            const double newTo = back + kept;
            after.from += newTo - s.to;
            s.to = newTo;
            before.to += back - s.from;
            s.from = back;
        }
        s.center = norm((s.from + s.to) / 2);
        return;
    }
}

void rotateGeometry(PieGeometry &g, double degrees)
{
    if (!std::isfinite(degrees) || degrees == 0 || g.form == PieForm::List || g.form == PieForm::Reel || g.form == PieForm::Control) {
        return;
    }
    const auto turn = [degrees](SliceGeometry &s) {
        s.from += degrees;
        s.to += degrees;
        // Keep each sector within one turn of 0 to 360, as layoutLevel() does,
        // so hitTest()'s one-turn tolerance holds.
        while (s.from >= 360) {
            s.from -= 360;
            s.to -= 360;
        }
        while (s.to <= 0) {
            s.from += 360;
            s.to += 360;
        }
        s.center = norm(s.center + degrees);
    };
    for (SliceGeometry &s : g.slices) {
        turn(s);
    }
    if (g.hasBack) {
        turn(g.back);
    }
    g.spanStart = norm(g.spanStart + degrees);
}

void shapeAsArc(PieGeometry &g, double around, const PieGeometry &base, const Metrics &m)
{
    const std::size_t n = g.slices.size();
    if (n == 0 || !std::isfinite(around) || g.form == PieForm::List) {
        return; // a list has no angles to arrange (audit PE-03)
    }
    const double room = base.span < 360 ? base.span : 360.0;
    double span = std::min(m.childArcSliceAngle * double(n), room);
    if (span >= 360.0 - 1e-9) {
        return; // as many slices as a whole ring holds: it stays whole
    }
    double start = around - span / 2;
    if (base.span < 360) {
        // Keep the arc inside the fan: measure from the fan's start.
        const double rel = std::fmod(std::fmod(start - base.spanStart, 360.0) + 360.0, 360.0);
        const double fromStart = rel > base.span + (360.0 - base.span) / 2 ? rel - 360.0 : rel;
        start = base.spanStart + std::clamp(fromStart, 0.0, base.span - span);
    }
    const double width = span / double(n);
    for (std::size_t i = 0; i < n; ++i) {
        SliceGeometry &s = g.slices[i];
        s.from = start + width * double(i);
        s.to = s.from + width;
        s.center = norm(s.from + width / 2);
    }
    g.form = PieForm::Arc;
    g.spanStart = norm(start);
    g.span = span;
}

bool fitArcOnScreen(PieGeometry &g, const PieGeometry &base, const Rect &screen, double reach)
{
    if (g.form != PieForm::Arc || g.slices.empty() || !std::isfinite(reach) || g.span >= 360) {
        return true;
    }
    const double out = g.radius + std::max(0.0, reach);
    const auto fits = [&](double turn) {
        // Sample each sector's outer edge every few degrees, both ends included.
        for (const SliceGeometry &s : g.slices) {
            const double from = s.from + turn, to = s.to + turn;
            const int steps = std::max(2, int(std::ceil((to - from) / 3)));
            for (int k = 0; k <= steps; ++k) {
                const Point p = pointAt(g.center, from + (to - from) * k / steps, out);
                if (p.x < screen.x - 1e-9 || p.y < screen.y - 1e-9 || p.x > screen.x + screen.width + 1e-9 || p.y > screen.y + screen.height + 1e-9) {
                    return false;
                }
            }
        }
        return true;
    };
    const auto insideFan = [&](double turn) {
        if (base.span >= 360) {
            return true;
        }
        const double rel = std::fmod(std::fmod(g.spanStart + turn - base.spanStart, 360.0) + 360.0, 360.0);
        return rel + g.span <= base.span + 1e-9;
    };
    if (fits(0)) {
        return true;
    }
    for (double d = 2; d <= 180; d += 2) {
        for (const double turn : {d, -d}) {
            if (insideFan(turn) && fits(turn)) {
                for (SliceGeometry &s : g.slices) {
                    s.from += turn;
                    s.to += turn;
                    s.center = norm(s.center + turn);
                }
                g.spanStart = norm(g.spanStart + turn);
                return true;
            }
        }
    }
    return false;
}

bool narrowArcToScreen(PieGeometry &g, const PieGeometry &base, const Rect &screen, double reach, double around, const Metrics &m)
{
    const std::size_t n = g.slices.size();
    if (g.form != PieForm::Arc || n == 0 || !std::isfinite(reach) || !std::isfinite(around)) {
        return false;
    }
    const double out = g.radius + std::max(0.0, reach);
    const auto visible = [&](double a) {
        const Point p = pointAt(g.center, a, out);
        return p.x >= screen.x - 1e-9 && p.y >= screen.y - 1e-9 && p.x <= screen.x + screen.width + 1e-9 && p.y <= screen.y + screen.height + 1e-9;
    };
    // Every direction the arc may take, a degree at a time; round a whole pie
    // twice, so that no stretch is cut in two where the counting starts.
    const bool whole = base.span >= 360;
    const double first = whole ? around - 360 : base.spanStart;
    const int steps = whole ? 720 : int(std::floor(base.span + 1e-9));
    const double least = m.minChildArcSliceAngle * double(n);
    double target = around;
    if (!whole) {
        // As an angle of the fan, outside it the nearer end.
        const double rel = norm(around - base.spanStart);
        target = base.spanStart + (rel <= base.span ? rel : rel > base.span + (360.0 - base.span) / 2 ? 0.0 : base.span);
    }
    double bestStart = 0, bestSpan = 0, bestOff = 1e9;
    const auto consider = [&](double from, double to) {
        const double span = std::min({to - from, m.childArcSliceAngle * double(n), 360.0});
        if (span < least - 1e-9) {
            return;
        }
        const double start = std::clamp(target - span / 2, from, to - span);
        const double off = std::fabs(start + span / 2 - target);
        if (off < bestOff - 1e-9) {
            bestStart = start;
            bestSpan = span;
            bestOff = off;
        }
    };
    int from = -1;
    for (int k = 0; k <= steps + 1; ++k) {
        const bool in = k <= steps && visible(first + k);
        if (in && from < 0) {
            from = k;
        } else if (!in && from >= 0) {
            consider(first + from, first + k - 1);
            from = -1;
        }
    }
    if (bestSpan <= 0) {
        return false;
    }
    const double width = bestSpan / double(n);
    for (std::size_t i = 0; i < n; ++i) {
        SliceGeometry &s = g.slices[i];
        s.from = bestStart + width * double(i);
        s.to = s.from + width;
        s.center = norm(s.from + width / 2);
    }
    g.spanStart = norm(bestStart);
    g.span = bestSpan;
    return true;
}

HubTextBox hubTextBox(const PieGeometry &g)
{
    HubTextBox box;
    const double h = g.hubRadius;
    box.center = g.center;
    box.width = 1.6 * h; // a whole hub: most of its diameter
    if (g.form == PieForm::EdgeFan) {
        // A box of two lines wholly inside the visible half (the side the fan
        // opens to): a margin past the diameter, its far corners on a circle
        // just inside the hub. The box is upright whatever way the fan faces,
        // so find the widest one along the fan's centre line (themes' check on
        // XC-1: a box as wide as the hub ran off a left or right edge).
        // Tall enough for the name and a second line, the hub's description,
        // as a round pie's hub has (the maintainer, 2026-12-22: "a second
        // line in fan hubs, for every fan"): a 12 px name and a 10 px line at
        // zoom 1 in Ember. Kept as wide as the one-line box was by sitting
        // closer to the diameter and reaching nearer the hub's edge.
        // PLACEHOLDER factors.
        const double m = 0.03 * h;
        const double t = 0.58 * h;
        const double reach = 0.97 * h;
        const double dir = g.spanStart + g.span / 2;
        const Point u{std::sin(dir * degToRad), -std::cos(dir * degToRad)};
        const auto fits = [&](double d, double w) {
            const Point c{g.center.x + u.x * d, g.center.y + u.y * d};
            for (const double dx : {-w / 2, w / 2}) {
                for (const double dy : {-t / 2, t / 2}) {
                    const Point q{c.x + dx, c.y + dy};
                    const double along = (q.x - g.center.x) * u.x + (q.y - g.center.y) * u.y;
                    // (A rounding hair's grace: the lowest place puts the
                    // near edge exactly on the margin.)
                    if (distance(q, g.center) > reach || along < m - 1e-9 * h) {
                        return false;
                    }
                }
            }
            return true;
        };
        double bestW = 0, bestD = m + t / 2;
        // From the lowest the box can sit (its near edge on the margin),
        // where an upright box in a half disc is widest, outwards.
        for (int k = 0; k <= 48; ++k) {
            const double d = m + t / 2 + reach * k / 48.0;
            double lo = 0, hi = 2 * reach;
            for (int it = 0; it < 30; ++it) {
                const double mid = (lo + hi) / 2;
                (fits(d, mid) ? lo : hi) = mid;
            }
            if (lo > bestW + 1e-9) {
                bestW = lo;
                bestD = d;
            }
        }
        box.center = pointAt(g.center, dir, bestD);
        box.width = bestW;
        box.height = t;
    } else if (g.form == PieForm::CornerFan) {
        // A box of two lines wholly inside the visible quarter: its far
        // corner on a circle just inside the hub, a margin off both edges.
        const double m = 0.08 * h;
        const double t = 0.5 * h; // two lines at the look's sizes (PLACEHOLDER)
        const double reach = 0.95 * h;
        const double w = std::max(0.0, std::sqrt(std::max(0.0, reach * reach - (m + t) * (m + t))) - m);
        // The quarter opens along spanStart and spanStart + 90; one is
        // horizontal (90 or 270) and the other vertical (0 or 180).
        const double a = norm(g.spanStart), b = norm(g.spanStart + 90);
        const bool aHorizontal = std::fabs(std::sin(a * degToRad)) > 0.5;
        const double horizontal = aHorizontal ? a : b, vertical = aHorizontal ? b : a;
        box.center = pointAt(pointAt(g.center, horizontal, m + w / 2), vertical, m + t / 2);
        box.width = w;
        box.height = t;
    }
    if (box.height <= 0) {
        box.height = g.form == PieForm::EdgeFan ? 0.5 * h : 1.2 * h;
    }
    return box;
}

PieForm fanFormFor(std::size_t count, const Metrics &m)
{
    const double need = double(count) * std::max(0.0, m.minSliceArc);
    if (need <= 90 + 1e-9) {
        return PieForm::CornerFan;
    }
    if (need <= 180 + 1e-9) {
        return PieForm::EdgeFan;
    }
    return PieForm::Full;
}

Point platePosition(const PieGeometry &g, double gap)
{
    return pointAt(g.center, norm(g.spanStart + g.span / 2), g.radius + gap);
}

IconBox iconBox(const PieGeometry &g, const SliceGeometry &s)
{
    // The largest circle in the sector, centred on its direction: it must
    // clear the inner and outer rims and both sides; an upright square
    // inscribed in it fits the sector whatever the direction.
    // Past the dead zone: a band that starts under a host widget (Anchor::
    // anchorRadius) shows its icons beyond the widget.
    const double inner = std::max(g.innerRadius, g.hubRadius);
    const double outer = g.radius;
    const double half = std::min(90.0, (s.to - s.from) / 2) * degToRad;
    const double sinHalf = std::sin(half);
    double rho = std::min((outer - inner) / 2, outer * sinHalf / (1 + sinHalf));
    rho = std::max(0.0, rho);
    // As near the middle of the band as the sides allow.
    double d = std::max((inner + outer) / 2, sinHalf > 0 ? rho / sinHalf : outer);
    d = std::min(d, outer - rho);
    IconBox box;
    box.distance = d;
    box.center = pointAt(g.center, s.center, d);
    box.side = rho * std::sqrt(2.0);
    return box;
}

void arrangeSlices(PieGeometry &g, const std::vector<std::optional<std::size_t>> &order)
{
    std::vector<SliceGeometry> kept;
    for (std::size_t k = 0; k < g.slices.size() && k < order.size(); ++k) {
        if (order[k]) {
            SliceGeometry s = g.slices[k];
            s.index = *order[k];
            kept.push_back(s);
        } else {
            g.hasEmptySlots = true;
        }
    }
    g.slices = std::move(kept);
}

const SliceGeometry *sliceFor(const PieGeometry &g, std::size_t index)
{
    for (const SliceGeometry &s : g.slices) {
        if (s.index == index) {
            return &s;
        }
    }
    return nullptr;
}

double rowTop(const PieGeometry &g, std::size_t row)
{
    if (row < g.rowTops.size()) {
        return g.rowTops[row];
    }
    return g.headerHeight + g.rowHeight * double(row);
}

double listHeight(const PieGeometry &g)
{
    if (g.slices.empty()) {
        return g.headerHeight;
    }
    return rowTop(g, g.slices.size() - 1) + g.rowHeight;
}

Hit hitTest(const PieGeometry &g, Point p)
{
    if (g.form == PieForm::Reel || g.form == PieForm::Control) {
        return {};
    }
    if (g.form == PieForm::List) {
        const double dx = p.x - g.center.x, dy = p.y - g.center.y;
        if (dx < 0 || dx > g.width || dy < 0 || g.rowHeight <= 0) {
            return {};
        }
        // The header and the separators aim nothing.
        for (std::size_t row = 0; row < g.slices.size(); ++row) {
            const double top = rowTop(g, row);
            if (dy >= top && dy < top + g.rowHeight) {
                return {Hit::Kind::Slice, row};
            }
        }
        return {};
    }
    if (distance(g.center, p) < g.hubRadius) {
        return {Hit::Kind::Hub, 0};
    }
    if (g.slices.empty()) {
        return {};
    }
    const double a = angleOf(g.center, p);
    const auto inSector = [a](const SliceGeometry &s) {
        // Sectors may run past 360 or start below 0; test the angle both ways.
        for (double candidate : {a, a + 360.0, a - 360.0}) {
            if (candidate >= s.from && candidate < s.to) {
                return true;
            }
        }
        return false;
    };
    if (g.hasBack && inSector(g.back)) {
        return {Hit::Kind::Back, g.back.index};
    }
    for (const SliceGeometry &s : g.slices) {
        if (inSector(s)) {
            return {Hit::Kind::Slice, s.index};
        }
    }
    if (g.hasEmptySlots && (g.span >= 360 || norm(a - g.spanStart) < g.span)) {
        return {}; // an empty slot
    }
    // Outside a fan's span: the nearer end slice.
    const SliceGeometry &first = g.slices.front(), &last = g.slices.back();
    return {Hit::Kind::Slice, gap(a, first.from) <= gap(a, last.to) ? first.index : last.index};
}

} // namespace ticktock::pieengine
