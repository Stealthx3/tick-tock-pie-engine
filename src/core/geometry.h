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

#include <algorithm>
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

/// Sizes and thresholds, all at zoom 1. PLACEHOLDER values unless marked:
/// most sizes are not set by the design documents yet; commitDistance is the
/// motion studies' guess (desktop "chain": rim + 60 px). Decided: the hub is
/// 0.36 of the rim (maintainer, 2026-12-01; docs/decisions.md). zoomStep is
/// approved (looks spec, edition 5.13: effects.zoomStep, factor 1.12).
/// See docs/status.md, Open points.
struct Metrics {
    double radius = 150; ///< Outer rim of the drawn pie (kept at 150, maintainer 2026-12-01).
    double hubRadius = 0.36 * 150; ///< 0.36 of the rim, 54 (decided 2026-12-01). The hub is the only dead zone (rule 1.12).
    double ringWidth = 102; ///< PLACEHOLDER. Depth of each further child ring.
    /// A parent node in a chain (artbook p. 19): the mode-node plate's
    /// generator (media.js node()) draws a node of radius 40 beside a pie of
    /// radius 220, so 40/220 (about 0.18) of the rim: 27.3 at the 150 rim,
    /// scaled with zoom like the rim (2026-12-06; was 22, measured by eye on
    /// the plate, and before that a 16 px placeholder).
    double nodeRadius = 40.0 / 220.0 * 150;
    /// How far past the rim a submenu opened by a key or a click from child
    /// rings is placed (node chain). It no longer commits anything: movement
    /// alone never opens a submenu (pie navigation rule, 2026-12-01). A
    /// physical distance, in millimetres, the same at every zoom (decided
    /// 2026-12-01). PLACEHOLDER value: 16 mm is the motion studies' 60 px on a
    /// 96 DPI screen.
    double commitDistanceMm = 16;
    /// Logical pixels per millimetre on the pie's screen. The renderer sets it
    /// from the screen (PieController.pixelsPerMillimetre); 96 DPI by default.
    double pixelsPerMm = 96.0 / 25.4;
    /// DEPRECATED: the commit distance in pixels before it became physical,
    /// 60 px (the same distance at 96 DPI). The engine no longer reads it;
    /// kept so code written against it still compiles. Use
    /// commitDistancePx().
    double commitDistance = 60;
    double listRowHeight = 32; ///< PLACEHOLDER. Rows of a list (below the third level, rule 2.23).
    double listWidth = 260; ///< PLACEHOLDER.
    /// The themed list's header (rule 2.42: a header naming the target): the
    /// target's name, its line below and a rule of ticks, above the first
    /// row of a List form's first level. 58, as plate p. 60 draws it (artbook
    /// ed. 5.17, the generator's `menuList` head).
    double listHeaderHeight = 58;
    /// A separator in a list (rule 2.42: separators as rows of ticks): its
    /// own short row between two rows, which aims nothing. 13, as plate p. 60
    /// draws it.
    double listSeparatorHeight = 13;
    double zoomStep = 1.12; ///< One notch (approved 2026-11-30: looks spec, effects.zoomStep).
    double minZoom = 0.5; ///< PLACEHOLDER (open point: remembered zoom and its limits).
    double maxZoom = 3.0; ///< PLACEHOLDER.
    double hollowRimDepth = 0.25; ///< Rule 2.32: a hollow ring's slices sit on a rim about a quarter of the radius deep (fraction of radius).
    double hollowGap = 8; ///< PLACEHOLDER. Space between the content's corners and a hollow ring's opening.
    double homeDotRadius = 12; ///< PLACEHOLDER. The dot in a hollow ring's middle that leads home (rule 2.32).
    /// Degrees each slice of a child ring takes in its arc. PLACEHOLDER: about
    /// 24 on plates p. 20 and desktop-1 (four slices in about 95 to 100).
    double childArcSliceAngle = 24;
    /// The narrowest a child ring's slice gets to keep its arc on the screen
    /// (narrowArcToScreen()), in degrees; with less room the level is a list.
    /// PLACEHOLDER: in the first ring 12 degrees are 46 px, about a fingertip,
    /// and a corner's quarter fan already has slices this narrow.
    double minChildArcSliceAngle = 12;
    /// Space between a pie (or a child ring) and the child ring outside it, so
    /// the ring clears the rim a look draws (themes: Ember's tick band reaches
    /// 1.129 of the radius). PLACEHOLDER: 0.14 of the rim, as on the plates.
    double childRingGap = 0.14 * 150;
    /// How far a look may draw past the rim (Ember's tick band reaches 1.129
    /// of the radius), at zoom 1. Placement keeps it on screen: a pie closer
    /// to an edge than its rim plus this becomes a fan, and a hollow ring, a
    /// control or a reel shifts until rim and overhang fit (audit LW-29).
    /// PLACEHOLDER: the same 0.14 of the rim as childRingGap.
    double rimOverhang = 0.14 * 150;
    /// Space kept between the hub and a screen edge, in logical pixels at
    /// every zoom, so the hub's own ring is never cut (audit XC-1, LW-29; the
    /// title-bar pie's rule). PLACEHOLDER.
    double hubEdgeMargin = 8;
    std::size_t maxSlices = 8; ///< Rule 2.21: more than eight become a reel.
    /// The narrowest a slice of a fan should be, in degrees (audit LW-11: the
    /// Timepiece packed 7 to 8 slices into a quarter, 11 to 13 degrees each,
    /// and its icons shrank to 6 to 8 px). Hosts that place their own fans
    /// pick the form with fanFormFor(), and offsetFromBack() keeps it. A pie
    /// summoned at a corner is the exception: its flush quarter fan (XC-1)
    /// keeps every slice, however narrow, and the icon preview bubble makes
    /// up for it (design question 28, the maintainer, 2026-12-10: "Quarter
    /// fan wins"). PLACEHOLDER: the live walk's 30.
    double minSliceArc = 30;
    /// Levels drawn as pies: the first pie and three levels of submenus under
    /// it; below the third submenu level the rest opens as a list (rule 2.23).
    /// Counted as the artbook's node-chain plate (p. 19) draws it: Home, then
    /// Apps, then Files, then Documents, all pies.
    std::size_t maxPieDepth = 4;
    /// A Back slice in every child pie of a node chain (decided 2026-12-01,
    /// then removed for now the same day: it moved every item, so a
    /// category's default was no longer one straight stroke away). Off; the
    /// code stays for after human testing.
    bool backSlice = false;
    /// Offset a child slice that points back at the previous node
    /// (offsetFromBack(), decision 32, audit LW-69). Off since 2026-12-13:
    /// it left that slice and a neighbour narrower or wider than the rest
    /// (the maintainer on the release candidate's Apps submenus: "They should
    /// be even slices"). Every slice of a child pie is the same angle and
    /// keeps its direction, so the category's default stays one straight
    /// stroke away. A slice drawn over the parent node wins there (audit
    /// PE-01), so the one pointing back is no harder to hit. The code stays.
    bool offsetBack = false;

    /// The commit distance in logical pixels on this screen.
    double commitDistancePx() const
    {
        return commitDistanceMm * pixelsPerMm;
    }
};

enum class PieForm {
    Full, ///< A whole pie around its hub.
    EdgeFan, ///< A half circle facing into the screen (rule 1.6).
    CornerFan, ///< PLACEHOLDER: a quarter fan into the screen (open point, decision log "Edges").
    List, ///< Below the third level (rule 2.23); also stands in for the A to Z reel (rule 2.21) when no controls are available.
    Reel, ///< More than eight items, or a reel slice: the A to Z reel in the pie's place (rules 2.15, 2.21), drawn and driven by tick-tock-controls.
    Control, ///< A control slice opened in the pie's place as a pie of its own (rule 2.7), drawn and driven by tick-tock-controls.
    /// A child ring as a short arc outside the slice it came from (the
    /// maintainer, 2026-12-04, as plates p. 20 and desktop-1 draw it): the
    /// ring's band, but only `span` degrees of it from `spanStart`.
    Arc,
};

/// A fan placed by its host instead of by the screen edges. Pies opened from
/// The Timepiece use it: the clock's home fan, the status pie and the Tray pie
/// radiate from the clock or band that opened them and rest on the
/// Timepiece's inner edge, a half circle along an edge and a quarter fan in a
/// corner (rules 4.2, 4.13 to 4.15). The host knows which edge and corner the
/// Timepiece sits in; the engine does not guess it from the pointer.
struct Anchor {
    PieForm form = PieForm::EdgeFan; ///< EdgeFan (span 180) or CornerFan (span 90).
    double spanStart = 270; ///< First angle the slices cover, clockwise (270: left, up, right).
    /// No hub of its own: the host's widget (the clock, a band) takes the
    /// hub's place, so the aimed item's name sits on a plate past the fan's
    /// apex instead (rule 4.2). The dead zone around the apex stays.
    bool hubless = true;
    /// Radius of the dead zone around the apex at zoom 1, where the host's
    /// widget sits; negative: Metrics::hubRadius.
    double deadRadius = -1;
    /// The host's widget at the apex (the clock), as a radius in px that holds
    /// at every pie zoom (it is not scaled by it); negative: none. When set it
    /// replaces `deadRadius`: the dead zone is exactly the widget, so aiming
    /// starts at its edge, and the slices' fill reaches in under it with no
    /// gap (the maintainer, 2026-12-04). The rim stays at least half a band
    /// past it (PLACEHOLDER), so a large widget never swallows the slices.
    double anchorRadius = -1;
    /// With `anchorRadius`: the slices start at the apex, under the widget
    /// (inner radius 0); false: at the widget's edge.
    bool slicesUnderAnchor = true;
    /// The host's whole widget on screen (the Timepiece's clock and band), in
    /// screen coordinates; empty (width or height 0): none. A submenu opened
    /// from this fan as a pie keeps its rim, and what is drawn past
    /// it, clear of this rect by Metrics::hubEdgeMargin (audit LW-70).
    Rect hostRect;

    /// A hollow ring (rule 2.32), with form Full: a whole ring around content
    /// that must stay in view (a thumbnail, a file icon, a text selection, a
    /// small widget, rule 2.39). The ring centers on `target` and its opening
    /// is the hub: nothing is aimed there, and only the dot in the middle
    /// leads home. The rim is Metrics::hollowRimDepth of the radius deep and
    /// the ring is the size of a regular pie, unless the content needs a
    /// larger opening (PLACEHOLDER: the documents do not say what happens
    /// then; the Table opens it only for widgets up to 200 px, rule 2.39).
    /// `hubless` puts the hub's text on a plate below the ring (rule 2.39,
    /// plate p. 123), as platePosition() places it; otherwise the look draws
    /// it in the opening. Note that `hubless` defaults to true (for The
    /// Timepiece's fans): set it to false for a ring with no plate.
    bool hollow = false;
    Rect target; ///< The content, in screen coordinates (hollow rings only).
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
    double hubRadius = 0; ///< Scaled by zoom. In a hubless fan, the dead zone around the apex.
    bool hubless = false; ///< Anchored with Anchor::hubless: draw no hub; name the aimed item on a plate past the apex.
    bool hollow = false; ///< A hollow ring (rule 2.32): the hub is an open viewport onto the content; draw no hub disc.
    double homeDotRadius = 0; ///< Hollow rings: the dot in the middle that leads home; the rest of the opening only takes no aim.
    double innerRadius = 0; ///< Where this level's band starts (hub rim, or the ring inside it).
    /// A fan anchored with Anchor::anchorRadius (and the child rings around
    /// it): the host widget's radius, which is also the dead zone; 0 otherwise.
    /// The band may start under it (`innerRadius` 0); nothing is aimed there.
    double anchorRadius = 0;
    double radius = 0; ///< Where its band ends (the drawn rim).
    double rowHeight = 0; ///< Lists only.
    double width = 0; ///< Lists only.
    /// Lists only: the header above the first row (rule 2.42), 0 for none.
    double headerHeight = 0;
    /// Lists only: each row's top, from `center`'s y (the plate's top): after
    /// the header and the separators before it. Empty: rows one after the
    /// other from the top, `rowHeight` apart.
    std::vector<double> rowTops;
    std::vector<SliceGeometry> slices;
    /// A child pie in a node chain has a Back slice in the back direction,
    /// toward the previous node (decided 2026-12-01; addBackSlice()). Its
    /// `index` is the level's item count: it is no item.
    bool hasBack = false;
    SliceGeometry back;
    /// Some slots hold no slice (arrangeSlices()): a direction into one aims
    /// nothing, as a gap does.
    bool hasEmptySlots = false;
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
/// `anchor`, for a first level (ring 0) that is not a list, places a fan with
/// its apex exactly at `at`, in the anchor's form and direction, with no
/// clamping to the screen and no edge rules. A pull slice changes nothing
/// here: no form keeps room for its notch past the rim, since the ring turns
/// the pulled slice toward the pointer and room in one direction is enough
/// (decision 17 refined, 2026-12-10; every form since 2026-12-16).
PieGeometry layoutLevel(std::size_t count,
                        const std::vector<bool> &enabled,
                        Point at,
                        const Rect &screen,
                        double zoom,
                        std::size_t depth,
                        std::size_t ring,
                        const Metrics &metrics,
                        const PieGeometry *surrounds = nullptr,
                        const Anchor *anchor = nullptr);

/// Adds the Back slice to a whole pie (decided 2026-12-01): a sector centred
/// on `backAngle`, the direction of the previous node. The pie then has one
/// sector more, all of the same width; the items keep their clockwise order
/// and take the other sectors, starting where they move least from their
/// usual directions, so a slice that pointed back at the parent is rotated
/// away and the others barely move. Only for PieForm::Full; fans, rings
/// around a hub and lists are left alone.
void addBackSlice(PieGeometry &g, double backAngle);

/// Offsets a child slice that points back at the previous node (decided
/// 2026-12-01, 32; the slice is hard to hit there). In a whole pie, the slice
/// whose direction lies within a quarter of a sector of `backAngle` is split
/// there and keeps the larger part: it ends at the back direction when that
/// lies clockwise of its direction, else starts there, and the neighbour on
/// the back side runs up to it (audit LW-69). No slice ends up narrower than
/// Metrics::minSliceArc: a kept part under it takes the rest from the far
/// neighbour. Every other slice keeps its direction, so a default in line
/// with the stroke stays one straight stroke away; with the back direction
/// between two slices nothing moves. Only for PieForm::Full.
void offsetFromBack(PieGeometry &g, double backAngle, const Metrics &m = Metrics{});

/// Turns a level's ring by `degrees` clockwise about its centre: every
/// slice's from, to and direction, the Back slice and a fan's spanStart. The
/// hub (centre, radii) does not turn (the rotating pull, decision 17 refined,
/// 2026-12-10: the hub stays upright). Lists, reels and controls are left as
/// they are.
void rotateGeometry(PieGeometry &g, double degrees);

/// Shapes a child ring (`ring` > 0, laid out by layoutLevel()) as a short
/// arc outside the slice it came from (decided 2026-12-04): its slices take
/// Metrics::childArcSliceAngle each, in order clockwise, centred on `around`
/// (that slice's direction). Inside a fan the arc stays within the fan's
/// span. When the slices need the whole circle the ring stays whole.
void shapeAsArc(PieGeometry &g, double around, const PieGeometry &base, const Metrics &m);

/// Turns a child-ring arc (shaped by shapeAsArc()) the least it takes so
/// that every slice, out to its rim plus `reach` (logical px with zoom
/// applied: what a look draws past the rim), lies on `screen`. A ring around a pie near an edge would otherwise run
/// off it (the child-ring side of tick-tock-windows' pull finding). Inside a
/// fan the arc stays within the fan's span. When no turn fits, the arc stays
/// where it was. Anything but an Arc is left alone. True when the arc (or
/// what is no arc) lies on the screen now.
bool fitArcOnScreen(PieGeometry &arc, const PieGeometry &base, const Rect &screen, double reach);

/// For an arc that no turn brings on screen: its slices get narrower, down to
/// Metrics::minChildArcSliceAngle, in the directions where a slice out to the
/// rim plus `reach` lies on the screen (and, inside a fan, in the fan's span),
/// as near `around` as it goes. False, and the arc unchanged, when they do not
/// have that much room in one piece.
bool narrowArcToScreen(PieGeometry &arc, const PieGeometry &base, const Rect &screen, double reach, double around, const Metrics &m);

/// Where the hub's text goes, and how big it may be, so it is never cut: a
/// whole hub's middle; in an edge fan the visible half, two lines tall (the
/// name and the description, as a round pie's hub); in a corner fan,
/// whose apex sits in the screen's corner and whose hub is cut to a quarter
/// (XC-1), a box of two lines wholly inside that quarter. Logical px, zoom
/// applied. Looks wrap or elide their text to `width`.
struct HubTextBox {
    Point center;
    double width = 0;
    double height = 0;
};
HubTextBox hubTextBox(const PieGeometry &level);

/// The narrowest fan that gives `count` slices at least Metrics::minSliceArc
/// each (audit LW-11): CornerFan (90 degrees) while it holds them, else
/// EdgeFan (180), else Full. For hosts that anchor their own fans, such as
/// The Timepiece at a screen corner choosing a half fan along its band.
PieForm fanFormFor(std::size_t count, const Metrics &m);

/// Where a hubless fan's plate goes: on the fan's center line, `gap` past its
/// rim (rule 4.2). For a hollow ring with a plate, straight below the ring
/// (rule 2.39, plate p. 123).
Point platePosition(const PieGeometry &fan, double gap);

/// Where a parent node's name goes in a chain (audit LW-08: names ran under
/// the next pie's rim): the direction from the node, clockwise from 12
/// o'clock, clearest of `links`, the directions from the node to the levels
/// before and after it. Straight below (180) whenever that is at least 60°
/// from every link, as the mode-node plate draws it; otherwise the direction
/// farthest from them (in 15° steps; the one nearer below on a tie).
double nodeLabelAngle(const std::vector<double> &links);

/// How far a control reaches from its centre on each side, at zoom 1, with
/// everything it draws past its rim (its orbits).
struct Room {
    double left = 0;
    double top = 0;
    double right = 0;
    double bottom = 0;
    bool operator==(const Room &) const = default;
    double most() const
    {
        return std::max({left, top, right, bottom});
    }
};

/// Lays out a control or a reel in the place of the pie it was opened from
/// (rule 2.7): a whole disc around `at`, the size of a pie at this zoom.
/// PLACEHOLDER: near a screen edge the disc moves just far enough to stay whole
/// on screen; the design documents do not say how a control meets an edge.
/// `room`: what it needs on each side; without one, the rim and rimOverhang all
/// round. Reels list their items as slices with no angles (the reel places them).
PieGeometry layoutInPlace(PieForm form, std::size_t count, const std::vector<bool> &enabled, Point at, const Rect &screen, double zoom, const Metrics &metrics, const std::optional<Room> &room = std::nullopt);

struct Hit {
    enum class Kind { None, Hub, Slice, Back };
    Kind kind = Kind::None;
    std::size_t slice = 0;
};

/// Which part of one level a point belongs to. Outside the hub every point on
/// the screen belongs to a slice of a pie: sectors run to the screen edge
/// (rule 1.12), so only the angle counts. In a fan, a direction outside the
/// fan's span goes to the nearer end slice. Lists hit by row. Reels and
/// controls hit nothing here: their own input mapping does (rule 2.7).
Hit hitTest(const PieGeometry &level, Point p);
/// A list's row `row`: its top, from the plate's top (`center`'s y).
double rowTop(const PieGeometry &list, std::size_t row);
/// A list's whole plate: header, rows and separators.
double listHeight(const PieGeometry &list);

/// A level laid out with one slot per entry of `order` (slotOrder() in
/// menu.h) shows item order[k] in slot k: each slice's `index` becomes that
/// item's, and a slot with no item keeps its sector but holds no slice.
void arrangeSlices(PieGeometry &g, const std::vector<std::optional<std::size_t>> &order);
/// The slice showing item `index`, or nothing.
const SliceGeometry *sliceFor(const PieGeometry &g, std::size_t index);

/// Where a slice's icon goes: the largest upright square that fits wholly
/// inside the slice's annular sector (between `innerRadius` and `radius`),
/// centred on the slice's direction, so an icon is never clipped in a narrow
/// fan or a child-ring arc (decided 2026-12-04). `distance` is from the level's
/// centre; a look caps `side` at its own icon size and keeps the centre.
struct IconBox {
    Point center;
    double distance = 0;
    double side = 0;
};
IconBox iconBox(const PieGeometry &level, const SliceGeometry &slice);

} // namespace ticktock::pieengine
