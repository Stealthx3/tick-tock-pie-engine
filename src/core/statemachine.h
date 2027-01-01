// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The pie's state machine. It consumes intents (summon, aim, step, select,
// back, home, zoom) that the input layer (tick-tock-input) derives from raw
// device input, and reports what the host must do: run the chosen item, swap
// to the home pie, or close. It never draws and never waits for animations
// (case study p. 28: never gate selection on an animation).

#pragma once

#include "geometry.h"
#include "menu.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ticktock::pieengine
{

enum class CloseReason {
    Chosen, ///< A leaf was selected.
    Cancelled, ///< Back to the hub and let go, Esc or right-click at the top level (rules 1.4, 1.12).
    Dismissed, ///< The host closed it (another pie took over, the screen went away).
    /// Another pie takes this one's place in the same spot (home to a context
    /// pie, a context pie to another): the look folds the slices into the hub
    /// over 90 ms and keeps the disc and hub, which the new pie takes over
    /// (motion studies, "Home and context swap in place"; audit F-04).
    Swap,
};

/// One open level: a pie (or list) showing the children of `item`.
struct Level {
    const MenuItem *item = nullptr; ///< Its items are this level's slices.
    std::size_t chosenFromParent = 0; ///< Which slice of the parent opened it.
    PieGeometry geometry;
    Point openedAt; ///< Where the stroke or click opened it (node chain), before the edge rules.
    bool placedByPointer = false; ///< Opened at a pointer position, not derived from its parent.
    /// A control or a reel in the place of the pie it was opened from (rule
    /// 2.7): it adds no node to a chain, and the pie it replaced is hidden
    /// until Back. Its input is the control's, not the engine's.
    bool inPlace = false;
    /// Degrees the ring is turned by a rotating pull (setPullAngle()); its
    /// geometry is already turned by it. 0 when no pull turns it.
    double rotation = 0;
    /// A control's own zoom (setSeparateControlZoom()), once it has one; a
    /// control never zoomed has none and takes the pie's. `geometry` stays at
    /// the pie's zoom: controlGeometry() is where the control really is.
    std::optional<double> ownZoom;
    /// What a control said it needs round its centre (setControlRoom()).
    std::optional<Room> room;
};

/// How a summon shows its menu.
enum class SummonForm {
    Auto, ///< Pies, fans, rings, reels and lists by the usual rules (2.21, 2.23).
    /// Every level a list: the themed list of rule 2.41 (Shift held on a
    /// right-click, per app, or system-wide for screen-reader users). The
    /// first list opens beside the summon point, as a classic menu does;
    /// submenus open beside their row; more than eight items stay a list (no
    /// A to Z reel). Controls still open in place (rule 2.7). See
    /// docs/menu-model.md, "The List form".
    List,
    /// Pies by the usual rules, as Auto, whatever the trigger: a host that
    /// says so explicitly is never switched to the list by
    /// summonFormFor() (an explicit form wins).
    Pie,
};

/// What summoned a menu, as far as the host's input event tells it.
struct SummonTrigger {
    bool secondaryButton = false; ///< A right-button press or its release (a context click).
    bool shift = false; ///< Shift was held in that event.
};

/// The form a summon opens in (rule 2.41; the maintainer, 2026-12-10): an
/// explicit List or Pie stays as asked; Auto becomes List when the trigger
/// was a right-button press or release with Shift held, so every pie, in
/// every component, has its classic list one Shift+right-click away.
constexpr SummonForm summonFormFor(SummonForm asked, SummonTrigger trigger)
{
    if (asked != SummonForm::Auto) {
        return asked;
    }
    return trigger.secondaryButton && trigger.shift ? SummonForm::List : SummonForm::Auto;
}

struct Callbacks {
    /// A leaf was chosen; `path` holds the ids from the root's first level down.
    std::function<void(const std::vector<std::string> &path, const MenuItem &item)> activated;
    /// The pie closed. Called after activated() for CloseReason::Chosen. When
    /// activated() or toggled() summons another pie, the old one is replaced
    /// and the new one stays open: no closed() follows for either.
    std::function<void(CloseReason)> closed;
    /// A deliberate click on the hub of a pie that is not the home pie: the
    /// host should open the home pie in the same spot (rules 1.4, 1.5),
    /// calling summon() with rootCenter().
    std::function<void()> homeRequested;
    /// A deliberate click on the hub of a home pie opened from a context
    /// pie's hub, at its top level (setBackTarget()): the host should reopen
    /// that context pie in the same spot (the maintainer, 2026-12-04; artbook
    /// plate hub-home). Nothing is chosen and the pie stays open.
    std::function<void()> backRequested;
    /// A flip slice was flipped (rules 2.12, 2.26); `checked` is its new state.
    /// The pie stays open unless a stroke ended on the slice.
    std::function<void(const std::vector<std::string> &path, const MenuItem &item, bool checked)> toggled;
    /// setItem() put an item in place: at once, or when what it waited for
    /// had ended. Called before changed().
    std::function<void()> itemReplaced;
    /// A dimmed slice of the newest level was chosen, by a click, a tap, a
    /// stroke that ends on it or its shortcut: nothing ran, and the hub says
    /// why (refused()). Called after changed(), each time anew, also for the
    /// same slice twice.
    std::function<void(std::size_t slice)> refused;
    /// Anything visible changed (aim, levels, zoom, mode), except a
    /// control's own zoom.
    std::function<void()> changed;
    /// controlZoom() or controlGeometry() changed: the open control was
    /// zoomed, or one opened or closed. Called before changed() when both
    /// do; a control's own zoom calls only this.
    std::function<void()> controlGeometryChanged;
    /// Asked when a control comes to the front (opened, or Back to it) with
    /// separate control zoom: the zoom remembered for it, or nothing for one
    /// never zoomed. `now` is the zoom of its own that it has already.
    std::function<std::optional<double>(const MenuItem &control, std::optional<double> now)> controlZoomFor;
};

class PieStateMachine
{
public:
    explicit PieStateMachine(Metrics metrics = {}, Callbacks callbacks = {});

    void setCallbacks(Callbacks callbacks);
    /// The pie's screen density, for physical distances (the commit
    /// distance); ignored unless positive and finite.
    void setPixelsPerMillimetre(double pixelsPerMm);

    /// Opens `menu` with its hub at `at`. `isHome` marks the home pie (its hub
    /// click does not ask for home again). `buttonHeld` is true when the
    /// summon itself is a press still held, such as a right-button context
    /// summon: releasing it on a slice chooses in one stroke, and releasing it
    /// in the hub without leaving keeps the pie open (motion studies).
    /// `anchor` opens the first level as a fan placed by the host, apex at
    /// `at` (pies opened from The Timepiece, rule 4.2); see Anchor.
    /// `form` List shows every level as a list (rule 2.41); it ignores
    /// `anchor`, since a list opens beside `at`.
    /// A pie moved to fit on screen (a corner's quarter fan, a hub kept clear
    /// of an edge, a hollow ring pushed off its content) opens away from the
    /// pointer, which may then rest on a slice. Then nothing is aimed until the pointer moves (the maintainer,
    /// 2026-12-25): see setPointerRests() and aimWaitsForMotion().
    void summon(const Menu &menu,
                Point at,
                const Rect &screen,
                Mode mode,
                bool isHome,
                bool buttonHeld = false,
                double zoom = 1.0,
                std::optional<Anchor> anchor = std::nullopt,
                SummonForm form = SummonForm::Auto);

    // Pointer intents (absolute positions on the pie's screen).
    void pointerMoved(Point p);
    void pointerPressed(Point p);
    void pointerReleased(Point p);
    /// The press or held summon ended without a release that means anything:
    /// a touch hold turned into another gesture, a second finger joined, the
    /// input area lost its grab. held() becomes false and nothing is chosen,
    /// opened or closed; the aim stays (tick-tock-input IN-2).
    void pointerCancelled();

    // Stepping and keys.
    void step(int delta); ///< One slice clockwise (+1) or counterclockwise (-1), skipping dimmed slices.
    void select(); ///< Choose the aimed slice (Enter, A).
    void back(); ///< One level out; at the top level, close (Esc, right-click; rule 1.12).
    void home(); ///< The hub's action, as if the hub were clicked.
    /// A slice of the current level whose shortcut matches. A dimmed slice
    /// is not chosen (false), but the hub names it and its line (why it is
    /// dimmed) until the next move or intent, so the key is seen to have
    /// landed (audit LW-51); refused() says which.
    bool quickSelect(const std::string &shortcut);

    // Controls (tick-tock-controls drives these while a control is open).
    /// Whether a host draws and drives controls. Without them a level of more
    /// than eight is a plain list and control slices are dimmed, as in format
    /// version 1. Set it before summon().
    void setControlsAvailable(bool available);
    /// Whether the host opens the home pie when the hub of a pie that is not
    /// the home pie is clicked (homeRequested). Off, such a hub never reads
    /// "Home" and a click on it does nothing, so the pie never offers what
    /// does not happen (audit LW-14). On by default.
    void setHomeAvailable(bool available);
    /// Whether a summon's point is where a pointer rests: a mouse's, a
    /// touchpad's, a hovering pen's, or the pointer a key summons at (true,
    /// the default). False for a finger (touch), which rests nowhere once it
    /// lifts: a touch-summoned pie aims as it always did. Read at each summon.
    void setPointerRests(bool rests);
    /// The open pie was moved to fit on screen, away from its summon point,
    /// and the pointer has not moved since (the maintainer, 2026-12-25). While
    /// it holds, a pointer report at the summon point (a new surface's enter
    /// under a still pointer) aims nothing, and the release of a held summon
    /// there chooses nothing; the keys aim as always. The first report more
    /// than restSlop() away, or any press, ends it. For a pie opened at a
    /// point, and for a hollow ring (Anchor::hollow) moved off its content:
    /// there the pointer rests where its first report on the content says,
    /// which aims nothing. Not for a fan the host places, nor a list.
    bool aimWaitsForMotion() const
    {
        return m_open && (m_restingAt.has_value() || m_restsOnContent);
    }
    /// How far (px) a pointer report may lie from the summon point and still
    /// be the pointer resting there: the summon point is often rounded to
    /// whole pixels while the pointer is not (fractional scale).
    static constexpr double restSlop()
    {
        return 1.5;
    }
    bool homeAvailable() const
    {
        return m_homeAvailable;
    }
    bool controlsAvailable() const
    {
        return m_controlsAvailable;
    }
    /// The newest level is a control or a reel in the pie's place: pointer,
    /// step and select intents are the control's and do nothing here.
    bool controlActive() const;
    /// Choose item `index` of the newest level, as a click would: a reel's pick
    /// at its marker (rule 2.15). A leaf runs and closes, a submenu opens in
    /// the reel's place, a flip slice flips, a control opens.
    void chooseItem(std::size_t index);
    /// A control finished with a selection, or an action that stays
    /// (Action::stays) has worked: the pie closes (CloseReason::Chosen).
    /// With `error`: the action did not work. The pie stays open, the slice
    /// can be chosen again, and the hub names it with `error` as its line
    /// (actionError()) until the aim moves. Nothing without an action under
    /// way (pending()).
    void done(const std::string &error = {});
    /// The path of the slice whose action runs while the pie stays open
    /// (Action::stays); empty: none. Until done() every other choice does
    /// nothing; aiming, Back and closing work as ever. A close ends it: a host
    /// whose action takes long asks this before done(), so that it does not
    /// close a pie opened since.
    const std::vector<std::string> &pending() const
    {
        return m_pending;
    }
    /// Why the action just chosen did not work, as given to done(); empty:
    /// nothing to say.
    const std::string &actionError() const
    {
        return m_failure.text;
    }
    /// A pull slice (ControlType::Pull) of the newest level was pulled past
    /// the rim to its notch and let go (rule 2.14): its action runs and the
    /// pie closes. Nothing else runs a pull slice: a click, a stroke, Enter or
    /// its shortcut only aims it. False, and nothing happens, for any other item.
    bool confirmPull(std::size_t index);
    /// The rotating pull (decision 17 refined, the maintainer, 2026-12-10):
    /// while pull slice `index` of the newest level is pulled, the level's
    /// ring turns so that slice's direction points at `angle` (degrees
    /// clockwise from 12: the pointer's direction from the centre), every
    /// move; the hub does not turn. tick-tock-controls calls it once the pull
    /// engages. False, and nothing turns, for anything but an enabled pull
    /// slice of a newest level drawn as a pie or fan.
    bool setPullAngle(std::size_t index, double angle);
    /// The pull ended (confirmed, cancelled, Esc, left): every level turns
    /// back to its own angles. Idempotent; Back and close call it too. The
    /// renderer eases the drawn ring back.
    void endPull();
    /// A button, finger or stroke is held down on the pie: a press, or the
    /// summon's own press while it lasts. Controls read it to grab a slice.
    bool held() const
    {
        return m_open && m_pressed;
    }
    /// The bound value of a flip slice changed elsewhere, or a radio group's
    /// current choice moved (a plain slice's mark, LW-38); `path` as in
    /// activated(). False for an unknown path, a gap or a control.
    bool setChecked(const std::vector<std::string> &path, bool checked);
    /// A slice's description changed elsewhere, such as a live value ("56%"
    /// on the status pie's Volume); `path` as in activated(), empty for the
    /// root (the hub's line at rest). The open pie shows it at once. False
    /// when no item has that path.
    /// `accessibleDescription`: what a screen reader says instead (see
    /// MenuItem); absent clears an earlier one, so the new text is said.
    bool setDescription(const std::vector<std::string> &path,
                        const std::string &description,
                        std::optional<std::string> accessibleDescription = std::nullopt);
    /// A slice was dimmed or undimmed elsewhere (the Table's Resize dims while
    /// Lock in place is on); `path` as in activated(). The open pie redraws at
    /// once: a dimmed slice loses its aim, takes no aim and cannot be chosen,
    /// stepping skips it. A level already open from it stays open. False for
    /// an unknown path or the root (it is no slice).
    bool setEnabled(const std::vector<std::string> &path, bool enabled);
    /// Puts `item` in the place of the open pie's slice at `path` (as in
    /// activated()): the same id, so the same slot. Everything about the slice
    /// may differ: its words, its action, whether it is a control or has
    /// items. The pie keeps its place, zoom and aim; only a slice that can no
    /// longer be chosen loses its aim. No opening plays.
    ///
    /// It waits while the slice is in use: its submenu, reel or control is
    /// open, or it is a pull slice being pulled. Then it takes its place when
    /// that ends (Back; for a pull, settleItems()), the newest one if there
    /// were more. A pie that closes first forgets it. What setChecked(), setDescription()
    /// and setEnabled() change meanwhile, they change in the waiting one too.
    ///
    /// False, and nothing happens: no pie is open, no slice has that path
    /// (the root is no slice), or another id. `item` is to pass validate(), as
    /// readMenuItem()'s does.
    bool setItem(const std::vector<std::string> &path, const MenuItem &item);
    /// Puts the items that waited for a pull in place, if it is over. Not done
    /// by endPull() or a release themselves: confirmPull() comes right after
    /// those, and must run what the person pulled. Call it once that event has
    /// been dealt with (PieController does).
    void settleItems();
    bool itemsWaiting() const
    {
        return !m_waiting.empty();
    }
    /// One level of the menu and the slices it draws dimmed (audit LW-40).
    struct DimmedLevel {
        std::vector<std::string> path; ///< Submenu ids from the root down; empty: the root.
        std::vector<std::string> ids; ///< The dimmed slices' ids, in slot order.
        std::vector<std::string> reasons; ///< Each one's description: why it is dimmed.
    };
    /// Every level of the menu last summoned that has slices, open or not,
    /// with the slices it draws dimmed: disabled, or a control the host
    /// cannot run. A gap, or a slice only loading (busy), is not counted.
    /// Levels with nothing dimmed are listed too, with no ids. Empty before
    /// the first summon. Lets the Pies settings preview dim what a live pie
    /// dims (PieController::dimmedSlices).
    std::vector<DimmedLevel> dimmedLevels() const;
    /// The id of the menu last summoned (its root's), empty before the first.
    const std::string &menuId() const
    {
        return m_menu.root.id;
    }
    /// Flip slices of the newest level that are on (the hub counts them, p. 42).
    std::size_t checkedCount() const;
    bool hasFlipSlices() const;
    /// The newest level is a pie of switches: it has flip slices and nothing
    /// else (gaps aside). Its hub counts what is on (artbook p. 42); a mixed
    /// pie's does not.
    bool onlyFlipSlices() const;

    /// Size only; directions and actions stay (rule 1.15). The open control's
    /// with separate control zoom, else the pie's.
    void zoomBy(int notches);
    /// A control has a zoom of its own (the maintainer, 2026-12-16: "Zoom
    /// values for controls should only affect the control that's been zoomed,
    /// not the pie"). Off (the default): the pie and its controls share one.
    void setSeparateControlZoom(bool separate);
    bool separateControlZoom() const
    {
        return m_separateControlZoom;
    }
    /// The open control's own zoom, clamped to the limits; nothing: it takes
    /// the pie's again (a reset). Moves nothing but controlGeometry().
    /// Ignored with no control open or without separate control zoom.
    void setControlZoom(std::optional<double> zoom);
    /// The room the open control needs on screen, at zoom 1: used in place of
    /// the rim and rimOverhang to place it, at its own zoom, for as long as it
    /// is open. Nothing: the usual room again. It never counts as less than
    /// the rim. Moves nothing but controlGeometry(). Ignored with no control
    /// open, or with a size that is no number.
    void setControlRoom(std::optional<Room> room);
    std::optional<Room> controlRoom() const
    {
        return controlActive() ? m_levels.back().room : std::nullopt;
    }
    /// The zoom the open control is drawn at: its own, else the pie's.
    double controlZoom() const
    {
        return m_controlZoom;
    }
    /// The open control's item (a reel's is its level's), or nullptr.
    const MenuItem *openControl() const
    {
        return controlActive() ? m_levels.back().item : nullptr;
    }
    /// Where the open control is, at controlZoom(): whole on screen, in the
    /// place of its pie. Centre, hub and rim only, no slices. Its level's own
    /// `geometry` is the same at the pie's zoom.
    const PieGeometry &controlGeometry() const
    {
        return m_controlGeometry;
    }
    /// Sets the open pie's zoom, clamped to the limits: a remembered zoom
    /// changed elsewhere (another process, the settings page) applies live.
    void setZoom(double zoom);
    /// The active input changed: the same path, re-laid out in `mode`. While
    /// a pie is open the re-layout waits for the next change the person makes
    /// to the layout anyway (a submenu, Back, a zoom), so slices never move
    /// under a pointer that is gliding to them (audit LW-30: a ring opened
    /// from the keyboard turned into a node chain as the mouse moved, and the
    /// click landed on another slice). mode() reads the layout's mode.
    void setMode(Mode mode);
    /// Whether child rings stay on the screen: with too little room a ring's
    /// slices get narrower, and with no room even then the level is a list
    /// beside the slice it came from, as is the level too deep for a ring.
    /// False (the default): a ring keeps its size and may run off the screen,
    /// as the keyboard's always have (docs/decisions.md, 2026-12-31). Read
    /// whenever a level is laid out.
    void setRingsKeepOnScreen(bool keep);
    bool ringsKeepOnScreen() const
    {
        return m_ringsKeepOnScreen;
    }
    void dismiss();
    /// Closes with CloseReason::Swap: another pie opens in this one's place.
    void swapOut();

    // State.
    bool isOpen() const
    {
        return m_open;
    }
    bool isHome() const
    {
        return m_isHome;
    }
    Mode mode() const
    {
        return m_mode;
    }
    double zoom() const
    {
        return m_zoom;
    }
    /// The form the open menu was summoned in.
    SummonForm summonForm() const
    {
        return m_form;
    }
    /// Where the node of level `level` is drawn and pressed, in a chain: the
    /// level's own middle where the newest level leaves it clear, else beside
    /// the newest level, on the side it came from. A submenu opens where it
    /// was clicked, inside its parent, so the parent's node makes room. Only
    /// the node moves: the level's geometry stays, for the way back.
    Point nodePosition(std::size_t level) const;
    const std::vector<Level> &levels() const
    {
        return m_levels;
    }
    std::optional<std::size_t> aimed() const
    {
        return m_aimed;
    }
    const MenuItem *aimedItem() const;
    /// The dimmed slice that was just chosen, by the pointer or its shortcut
    /// (LW-51; motion study "A slice that can't be used says why"): the hub
    /// names it and its line (why it is dimmed) until something else is aimed
    /// or chosen, or forgetRefused(). A pointer that stays where it was, on
    /// the same slice or in the hub, keeps it. Nothing is aimed meanwhile.
    std::optional<std::size_t> refused() const
    {
        return m_open ? m_refused : std::nullopt;
    }
    const MenuItem *refusedItem() const;
    /// Its time is over: the hub reads the pie again.
    void forgetRefused();
    /// The newest level's Back slice is aimed (a child pie in a node chain,
    /// decided 2026-12-01): choosing it goes back one level, and the hub
    /// names the level it goes back to. aimed() is empty meanwhile.
    bool backAimed() const
    {
        return m_open && m_backAimed;
    }
    /// The pointer is over a hub that leads home (artbook plate hub-home: the
    /// hub swaps the pie's name for Home while hovered): any pie but the home
    /// pie at its top level, and in a hollow ring only the dot in the middle
    /// (rule 2.32). A pie that is not the home pie only while homeAvailable(). Nothing is aimed meanwhile. Only once the pointer has left
    /// the hub since the level opened, so a pie summoned with the pointer in
    /// its hub shows its title.
    bool hubAimed() const
    {
        return m_open && m_hubAimed;
    }
    /// The name of what the home pie was opened from ("trip-photos.zip"):
    /// at the home pie's top level its hub then leads back there
    /// (backRequested) instead of doing nothing. Cleared when the pie closes.
    void setBackTarget(const std::string &target);
    const std::string &backTarget() const
    {
        return m_backTarget;
    }
    /// The hub leads back to backTarget(): a home pie at its top level with
    /// a back target.
    bool hubLeadsBack() const
    {
        return m_open && m_isHome && m_levels.size() == 1 && !m_backTarget.empty();
    }
    Point rootCenter() const;
    const Metrics &metrics() const
    {
        return m_metrics;
    }
    /// What the current hub reads: the aimed slice's label, or what the pie
    /// was summoned on (rule 1.3).
    std::string hubLabel() const;
    std::string hubDescription() const;
    /// What a screen reader says for the hub's line (MenuItem::spokenDescription).
    std::string hubSpokenDescription() const;

private:
    struct Target {
        enum class Kind { None, Hub, Slice, ParentNode, Back };
        Kind kind = Kind::None;
        std::size_t index = 0; ///< Slice index, or the level of a parent node.
        bool operator==(const Target &) const = default;
    };
    Target targetAt(Point p) const;
    void aim(std::optional<std::size_t> slice);
    /// `stroke`: a stroke ended on the slice, rather than a click or a key.
    void choose(std::size_t slice, std::optional<Point> at, bool stroke);
    /// Runs a leaf, or flips a switch, at `path` (it may be deeper than the open level).
    void run(const MenuItem &item, const std::vector<std::string> &path, bool stroke);
    bool quickSelectInside(const std::string &shortcut);
    void openSubmenu(std::size_t slice, std::optional<Point> at);
    void openInPlace(std::size_t slice);
    bool opensInPlace(const MenuItem &item, std::size_t depth) const;
    bool choosable(const MenuItem &item) const;
    bool isNode(std::size_t level) const;
    std::size_t baseOf(std::size_t level) const;
    void truncateTo(std::size_t level);
    void close(CloseReason reason);
    void relayout();
    /// Level `levelIndex` (a control or a reel) in its pie's place, at `zoom`.
    PieGeometry inPlaceAt(std::size_t levelIndex, Point at, double zoom, std::size_t slices, const std::vector<bool> &enabled, const std::optional<Room> &room = std::nullopt) const;
    /// Asks for the front control's remembered zoom (controlZoomFor).
    void adoptControlZoom();
    /// Brings controlZoom() and controlGeometry() up to date; says so if they changed.
    void updateControl();
    PieGeometry layoutFor(std::size_t levelIndex, Point at) const;
    /// layoutFor() before a list gets its header and separators (spaceList()).
    PieGeometry layoutUnspaced(std::size_t levelIndex, Point at) const;
    /// A list's header (the List form's first level, rule 2.42) and its
    /// separator rows: each row's top, and the list kept on screen.
    void spaceList(PieGeometry &list, std::size_t levelIndex) const;
    /// Where a submenu of an anchored pie, or a reel or control in its place,
    /// goes (LW-70): whole on screen, clear of the host's widget and rect.
    /// `reach`: how far the level reaches from its centre, zoom applied (its
    /// rim and what is drawn or pulled past it).
    Point besideAnchor(Point at, double reach) const;
    /// The item at `path` (ids from the root down), or nullptr.
    MenuItem *itemAt(const std::vector<std::string> &path);
    static MenuItem *itemUnder(MenuItem *from, const std::vector<std::string> &path, std::size_t skip);
    /// What setItem() has waiting for the item at `path`, or nullptr.
    MenuItem *waitingAt(const std::vector<std::string> &path);
    /// The slice is in use: setItem() waits.
    bool inUse(const MenuItem *item) const;
    void replaceItem(MenuItem *at, const MenuItem &item);
    /// Puts what waited in place, where it can be now; true if any was.
    bool placeWaiting();
    void clearFailure();
    PieGeometry layoutListFormLevel(std::size_t levelIndex, Point at, const std::vector<bool> &enabled) const;
    void notify();
    std::vector<std::string> pathTo(std::size_t slice) const;

    Metrics m_metrics;
    Callbacks m_cb;
    Menu m_menu; ///< Copy, so the levels' item pointers stay valid.
    Rect m_screen;
    std::optional<Anchor> m_anchor;
    Mode m_mode = Mode::NodeChain;
    bool m_ringsKeepOnScreen = false; ///< setRingsKeepOnScreen().
    std::optional<Mode> m_pendingMode; ///< setMode() while open: applied at the next layout change.
    /// Applies a pending mode (re-laying out the path); true if it did.
    bool applyPendingMode();
    bool m_open = false;
    bool m_isHome = false;
    bool m_controlsAvailable = false;
    bool m_homeAvailable = true;
    SummonForm m_form = SummonForm::Auto;
    double m_zoom = 1.0;
    bool m_separateControlZoom = false;
    double m_controlZoom = 1.0;
    PieGeometry m_controlGeometry;
    const MenuItem *m_controlItem = nullptr; ///< What updateControl() last saw open.
    std::vector<Level> m_levels;
    std::optional<std::size_t> m_aimed;
    bool m_backAimed = false; ///< The newest level's Back slice is aimed (then m_aimed is empty).
    std::optional<std::size_t> m_refused; ///< refused().
    /// Nothing runs on a dimmed slice: the hub says what it is and why.
    void refuse(std::size_t slice);
    /// Clears refused(); true (and notified by the caller) if it was set.
    bool clearRefused();
    /// The item the hub names: the aimed one, else a refused one.
    const MenuItem *hubItem() const;
    struct Waiting {
        std::vector<std::string> path;
        MenuItem item;
    };
    std::vector<Waiting> m_waiting; ///< setItem()s for slices in use.
    std::vector<std::string> m_pending; ///< pending().
    struct Failure {
        std::vector<std::string> path;
        std::string text;
    };
    Failure m_failure; ///< The slice whose action did not work, and why.
    std::optional<std::size_t> m_pulled; ///< The newest level's slice a rotating pull turns.
    bool m_hubAimed = false; ///< The pointer is over a hub that leads home (hubAimed()).
    /// A submenu opened under the pointer, which has not left its hub since: a
    /// press there (the second of a double-click) is no click on the hub.
    bool m_openedUnderPointer = false;
    bool m_hubArmed = false; ///< The pointer has left the newest level's hub since it opened.
    std::string m_backTarget; ///< setBackTarget(); cleared on close.
    unsigned long m_summons = 0; ///< Counts summons, so a callback that summons keeps its pie open.
    void aimBack();

    // The current stroke.
    bool m_pressed = false;
    bool m_summonPress = false; ///< The held press is the summon itself (or carried into a submenu).
    Target m_pressTarget;
    Target m_pointerTarget; ///< What the pointer was over when last heard of.
    bool m_pointerRests = true; ///< setPointerRests().
    std::optional<Point> m_restingAt; ///< aimWaitsForMotion(): the summon point the pointer rests at.
    bool m_restsOnContent = false; ///< aimWaitsForMotion() for a moved ring, before the pointer's first report.
    bool onContent(Point p) const; ///< On a hollow ring's content (Anchor::target), give or take restSlop().
    bool m_leftHub = false;
};

} // namespace ticktock::pieengine
