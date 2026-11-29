// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Layout and hit testing. Geometry lives here and looks live in the theme
// (case study p. 71): this file decides where slices point and which slice a
// point belongs to, never how anything is drawn.
//
// Conventions: logical pixels, y grows downward; angles in degrees, clockwise
// from 12 o'clock, in [0, 360).

#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace ticktock::pieengine
{

struct Point {
    double x = 0;
    double y = 0;
};

struct Rect {
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
};

enum class Mode {
    NodeChain, ///< Free pointers that travel: submenus open where the stroke ended (rule 1.9).
    ChildRing, ///< Inputs that step or spring back: submenus are concentric rings (rule 2.23).
};

/// Sizes and thresholds, all at zoom 1. PLACEHOLDER values: the sizes are not
/// set by the design documents yet; commitDistance and zoomStep are the motion
/// studies' guesses (desktop "chain": rim + 60 px; "zoom": 12% per notch).
/// See docs/status.md, Open points.
struct Metrics {
    double hubRadius = 48; ///< PLACEHOLDER. The hub is the only dead zone (rule 1.12).
    double radius = 150; ///< PLACEHOLDER. Outer rim of the drawn pie.
    double ringWidth = 102; ///< PLACEHOLDER. Depth of each further child ring.
    double nodeRadius = 16; ///< PLACEHOLDER. A parent node in a chain (artbook p. 19).
    double commitDistance = 60; ///< GUESS (motion studies): past the rim, a stroke opens the submenu.
    double listRowHeight = 32; ///< PLACEHOLDER. Rows of a list (below the third level, rule 2.23).
    double listWidth = 260; ///< PLACEHOLDER.
    double zoomStep = 1.12; ///< GUESS (motion studies): one wheel notch.
    double minZoom = 0.5; ///< PLACEHOLDER (open point: remembered zoom and its limits).
    double maxZoom = 3.0; ///< PLACEHOLDER.
    std::size_t maxSlices = 8; ///< Rule 2.21: more than eight become a reel.
    std::size_t maxPieDepth = 3; ///< Rule 2.23: below the third level, a list.
};

enum class PieForm {
    Full, ///< A whole pie around its hub.
    EdgeFan, ///< A half circle facing into the screen (rule 1.6).
    CornerFan, ///< PLACEHOLDER: a quarter fan into the screen (open point, decision log "Edges").
    List, ///< Below the third level (rule 2.23); also stands in for the A to Z reel (rule 2.21) until tick-tock-controls has it.
};

struct SliceGeometry {
    std::size_t index = 0; ///< Position in the menu level, clockwise.
    double from = 0; ///< Sector start angle.
    double to = 0; ///< Sector end angle (may exceed 360 for the sector that wraps).
    double center = 0; ///< Direction of the slice.
    bool enabled = true;
};

/// One level as laid out on screen.
struct PieGeometry {
    Point center; ///< The hub (pies) or the list's top-left corner (lists).
    PieForm form = PieForm::Full;
    double spanStart = 0; ///< First angle the slices cover, clockwise.
    double span = 360; ///< 360 full, 180 edge fan, 90 corner fan.
    double hubRadius = 0; ///< Scaled by zoom.
    double innerRadius = 0; ///< Where this level's band starts (hub rim, or the ring inside it).
    double radius = 0; ///< Where its band ends (the drawn rim).
    double rowHeight = 0; ///< Lists only.
    double width = 0; ///< Lists only.
    std::vector<SliceGeometry> slices;
};

/// Direction from `from` to `to`, clockwise from 12 o'clock.
double angleOf(Point from, Point to);
double distance(Point a, Point b);
/// Point at `dist` from `origin` in direction `angle`.
Point pointAt(Point origin, double angle, double dist);

/// Lays out `count` slices as a pie (or a list) whose hub is at `at`.
/// `ring` > 0 lays it out as the ring-th child ring around the hub of
/// `surrounds` (the root ring), taking its center and its fan shape.
/// `enabled` may be empty (every slice enabled) or have `count` entries.
PieGeometry layoutLevel(std::size_t count,
                        const std::vector<bool> &enabled,
                        Point at,
                        const Rect &screen,
                        double zoom,
                        std::size_t depth,
                        std::size_t ring,
                        const Metrics &metrics,
                        const PieGeometry *surrounds = nullptr);

struct Hit {
    enum class Kind { None, Hub, Slice };
    Kind kind = Kind::None;
    std::size_t slice = 0;
};

/// Which part of one level a point belongs to. Outside the hub every point on
/// the screen belongs to a slice of a pie: sectors run to the screen edge
/// (rule 1.12), so only the angle counts. In a fan, a direction outside the
/// fan's span goes to the nearer end slice. Lists hit by row.
Hit hitTest(const PieGeometry &level, Point p);

} // namespace ticktock::pieengine
