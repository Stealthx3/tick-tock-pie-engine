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
};

/// One open level: a pie (or list) showing the children of `item`.
struct Level {
    const MenuItem *item = nullptr; ///< Its items are this level's slices.
    std::size_t chosenFromParent = 0; ///< Which slice of the parent opened it.
    PieGeometry geometry;
    Point openedAt; ///< Where the stroke or click opened it (node chain), before edge rules.
    bool placedByPointer = false; ///< Opened at a pointer position, not derived from its parent.
};

struct Callbacks {
    /// A leaf was chosen; `path` holds the ids from the root's first level down.
    std::function<void(const std::vector<std::string> &path, const MenuItem &item)> activated;
    /// The pie closed. Called after activated() for CloseReason::Chosen.
    std::function<void(CloseReason)> closed;
    /// A deliberate click on the hub of a pie that is not the home pie: the
    /// host should open the home pie in the same spot (rules 1.4, 1.5),
    /// calling summon() with rootCenter().
    std::function<void()> homeRequested;
    /// Anything visible changed (aim, levels, zoom, mode).
    std::function<void()> changed;
};

class PieStateMachine
{
public:
    explicit PieStateMachine(Metrics metrics = {}, Callbacks callbacks = {});

    void setCallbacks(Callbacks callbacks);

    /// Opens `menu` with its hub at `at`. `isHome` marks the home pie (its hub
    /// click does not ask for home again). `buttonHeld` is true when the
    /// summon itself is a press still held, such as a right-button context
    /// summon: releasing it on a slice chooses in one stroke, and releasing it
    /// in the hub without leaving keeps the pie open (motion studies).
    /// `anchor` opens the first level as a fan placed by the host, apex at
    /// `at` (pies opened from The Timepiece, rule 4.2); see Anchor.
    void summon(const Menu &menu,
                Point at,
                const Rect &screen,
                Mode mode,
                bool isHome,
                bool buttonHeld = false,
                double zoom = 1.0,
                std::optional<Anchor> anchor = std::nullopt);

    // Pointer intents (absolute positions on the pie's screen).
    void pointerMoved(Point p);
    void pointerPressed(Point p);
    void pointerReleased(Point p);

    // Stepping and keys.
    void step(int delta); ///< One slice clockwise (+1) or counterclockwise (-1), skipping dimmed slices.
    void select(); ///< Choose the aimed slice (Enter, A).
    void back(); ///< One level out; at the top level, close (Esc, right-click; rule 1.12).
    void home(); ///< The hub's action, as if the hub were clicked.
    bool quickSelect(const std::string &shortcut); ///< A slice of the current level whose shortcut matches.

    void zoomBy(int notches); ///< Size only; directions and actions stay (rule 1.15).
    void setMode(Mode mode); ///< The active input changed; the same path, re-laid out.
    void dismiss();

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
    const std::vector<Level> &levels() const
    {
        return m_levels;
    }
    std::optional<std::size_t> aimed() const
    {
        return m_aimed;
    }
    const MenuItem *aimedItem() const;
    Point rootCenter() const;
    const Metrics &metrics() const
    {
        return m_metrics;
    }
    /// What the current hub reads: the aimed slice's label, or what the pie
    /// was summoned on (rule 1.3).
    std::string hubLabel() const;
    std::string hubDescription() const;

private:
    struct Target {
        enum class Kind { None, Hub, Slice, ParentNode };
        Kind kind = Kind::None;
        std::size_t index = 0; ///< Slice index, or the level of a parent node.
    };
    Target targetAt(Point p) const;
    void aim(std::optional<std::size_t> slice);
    void choose(std::size_t slice, std::optional<Point> at);
    void openSubmenu(std::size_t slice, std::optional<Point> at);
    void truncateTo(std::size_t level);
    void close(CloseReason reason);
    void relayout();
    PieGeometry layoutFor(std::size_t levelIndex, Point at) const;
    void notify();
    std::vector<std::string> pathTo(std::size_t slice) const;

    Metrics m_metrics;
    Callbacks m_cb;
    Menu m_menu; ///< Copy, so the levels' item pointers stay valid.
    Rect m_screen;
    std::optional<Anchor> m_anchor;
    Mode m_mode = Mode::NodeChain;
    bool m_open = false;
    bool m_isHome = false;
    double m_zoom = 1.0;
    std::vector<Level> m_levels;
    std::optional<std::size_t> m_aimed;

    // The current stroke.
    bool m_pressed = false;
    bool m_summonPress = false; ///< The held press is the summon itself (or carried into a submenu).
    Target m_pressTarget;
    bool m_leftHub = false;
};

} // namespace ticktock::pieengine
