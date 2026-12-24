// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The menu model: what a pie shows, independent of how it is drawn or driven.
// The shared data format for it is documented in docs/menu-model.md; this
// project owns it, and changes go through a pull request reviewed by
// tick-tock-shell (CLAUDE.md, "Shared interfaces").

#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ticktock::pieengine
{

/// What selecting a leaf asks the host to do. The engine never runs actions;
/// it reports the chosen item, and the host reads `type` and `args`.
struct Action {
    std::string type; ///< For example "window.activate". Empty: no action.
    std::map<std::string, std::string> args;
    /// Choosing it runs the action and leaves the pie open, its slice shown
    /// pressed, until the host says how it went (PieStateMachine::done()). For
    /// an action that can fail where the person should learn of it, such as
    /// starting an app. Plain leaves only.
    bool stays = false;

    bool operator==(const Action &) const = default;
};

/// The control types (rules 2.7 to 2.16, the music control and the calendar). A slice that declares one is
/// a control: it changes a value instead of running an action and closing.
enum class ControlType {
    None, ///< A plain slice or submenu.
    Dial, ///< The endless dial (rule 2.9), e.g. volume or seeking.
    DetentDial, ///< Stepped values that click at each step (rule 2.11).
    Flip, ///< The slice itself is a switch (rules 2.12, 2.26).
    ColorWheel, ///< Hue around the ring, tints toward the hub (rule 2.13).
    Pull, ///< Pulled past the rim to a notch to confirm its action (rule 2.14).
    Reel, ///< Its items spin along the rim (rule 2.15); also every level of more than eight (rule 2.21).
    HubPad, ///< Two linked values on the hub, presets as slices (rule 2.16).
    Music, ///< Whatever is playing (rule 1.5; the maintainer, 2026-12-16).
    /// A month of days with their events, in the pie's place (the Timepiece's
    /// Calendar slice; the maintainer, 2026-12-22).
    Calendar,
    /// A type this engine does not know, from a menu made for a newer one: the
    /// slice keeps its place, dimmed, and is never chosen. Control::name has
    /// what the menu called it.
    Unknown,
};

/// The name a menu document uses for a control type ("dial", "detent-dial",
/// "flip", "color-wheel", "pull", "reel", "hub-pad", "music", "calendar");
/// empty for None
/// and Unknown.
std::string controlTypeName(ControlType type);
/// The type for a name, or nothing for an unknown name.
std::optional<ControlType> controlTypeFromName(const std::string &name);

/// What a control slice is and what it is bound to. The engine never reads or
/// writes the bound value: tick-tock-controls does, by `binding` (case study
/// p. 40, "The control model": type, binding and placement are separate).
struct Control {
    ControlType type = ControlType::None;
    std::string binding; ///< The bound value, e.g. "output-volume". Required for dials, wheels and pads.
    std::map<std::string, std::string> args; ///< Extra settings for the binding (its units, its target, ...).
    std::string name; ///< ControlType::Unknown only: the type as the menu wrote it.

    bool operator==(const Control &) const = default;
};

/// One slice, or the root of a menu. An item with `items` is a submenu.
struct MenuItem {
    std::string id; ///< Stable among its siblings (rule 2.31): slices keep their place by id.
    std::string label; ///< Name shown in the hub while aimed (rule 1.3).
    std::string icon; ///< Freedesktop icon name; empty when text is the fallback (rules 1.13, 1.14).
    std::string description; ///< The hub's line of metadata (rule 1.3).
    /// Format version 2: what a screen reader says in place of `description`
    /// (docs/accessibility.md), where the drawn text does not read well, such
    /// as "…" for a value not known yet. Empty: say nothing. Absent: say
    /// `description`.
    std::optional<std::string> accessibleDescription;

    /// The description a screen reader says.
    const std::string &spokenDescription() const
    {
        return accessibleDescription ? *accessibleDescription : description;
    }
    std::string shortcut; ///< Key combination that quick-selects it, e.g. "Ctrl+X" (rule 2.35).
    bool enabled = true; ///< false: stays in its slot, dimmed (rules 2.28, 2.30).
    Action action;
    Control control; ///< Format version 2: the slice is a control (rule 2.7).
    /// A flip slice: the switch is on (rule 2.12). A plain slice: the current
    /// choice of a radio group, drawn as a flip slice's on state; choosing it
    /// runs its action as usual and the host moves the mark (setChecked()).
    bool checked = false;
    /// Format version 2: still loading (a scan not in yet, decision 46). The
    /// slice keeps its slot, shows a spinner instead of its icon, is dimmed
    /// and takes no aim; it cannot be chosen.
    bool busy = false;
    /// Format version 2: an empty slot. The slice keeps its place and its
    /// direction, so every other slice keeps its own (rule 2.30), but nothing
    /// is drawn there, it takes no aim and is never chosen, and screen readers
    /// skip it. No id or label needed; no action, items, control or shortcut.
    /// For layouts edited in System Settings (tick-tock-themes' pie layouts).
    bool gap = false;
    /// Format version 2: a short mark on the slice, such as how many unread
    /// notifications an app has (plate nt-history: "5"). Looks draw it as a
    /// small badge on the slice's rim; empty: none. At most 4 characters.
    std::string badge;
    /// Format version 2: what the item stands for, where looks treat it
    /// differently. "app": an application (an app slice, a favourite, a tray
    /// app), whose icon the hub previews above its name while it is aimed
    /// (rule 1.3). Empty: an ordinary item. Other values are kept but mean
    /// nothing yet.
    std::string kind;
    /// Format version 2: the app this item starts or stands for, as its
    /// desktop file id ("org.kde.kate", ".desktop" optional), where the
    /// owner knows it. Looks use it to find the theme's own icon for the app
    /// (tick-tock-themes, docs/app-icons.md), which `icon` alone cannot do
    /// when the app borrows a common icon name ("printer") or has none.
    /// A look may draw that icon in place of `icon`, so it is set only where
    /// the slice should show the app's icon. Empty: not known, or not an
    /// app. Independent of `kind`.
    std::string appId;
    /// Format version 2, submenus (and the root) only: the order of this
    /// level's slots when it opens as an edge fan (`fan`) or a corner fan
    /// (`corner`), each as entries "item:<id>" (a child by its id) or "empty"
    /// (a gap), along the fan's sweep from its counter-clockwise end. Absent:
    /// the corner follows the fan, the fan follows `items` (tick-tock-themes,
    /// docs/pie-layouts.md "Forms"; slotOrder()).
    struct FormLayouts {
        std::optional<std::vector<std::string>> fan;
        std::optional<std::vector<std::string>> corner;
        bool operator==(const FormLayouts &) const = default;
    };
    FormLayouts layouts;
    /// Format version 2: a separator comes before this item (rules 2.25 and
    /// 2.42), as the app's menu had one there. In a list it is a short row of
    /// ticks of its own between this item's row and the one before.
    bool separator = false;
    /// Format version 2: this item starts a named section (rule 2.25), such
    /// as "View"; a separator with that name comes before it. Empty: none.
    std::string section;
    /// Format version 2: one option of a radio group shown as its own item,
    /// as a list keeps the app's own items (rule 2.42: radio dots). Looks draw
    /// a radio dot, filled for the current choice (`checked`). A plain slice
    /// only: no control.
    bool radio = false;
    std::vector<MenuItem> items;

    /// A separator, named or not, comes before this item.
    bool startsSeparator() const
    {
        return separator || !section.empty();
    }

    bool isSubmenu() const
    {
        return !items.empty();
    }
    bool isControl() const
    {
        return control.type != ControlType::None;
    }
    bool isFlip() const
    {
        return control.type == ControlType::Flip;
    }
    bool operator==(const MenuItem &) const = default;
};

/// The slots of `level` in a fan form (corner: a corner fan, else an edge
/// fan): each slot the index of one of its items, or nothing for a gap,
/// counted along the sweep from the fan's counter-clockwise end. Uses
/// `layouts.corner`, else `layouts.fan`; nothing when neither is set or the
/// list names no item, meaning the items in their own order. An entry that
/// names no item, or one already placed, keeps its slot as a gap; an item no
/// entry names is not on that form's pie (docs/menu-model.md).
std::optional<std::vector<std::optional<std::size_t>>> slotOrder(const MenuItem &level, bool corner);

/// A whole menu: its root names what the pie was summoned on (rule 1.3), and
/// the root's items are the first level of slices, clockwise from the top.
struct Menu {
    MenuItem root;

    bool operator==(const Menu &) const = default;
};

/// Checks the rules the format promises; returns one message per problem,
/// each naming the item by its id path (for example "home/apps/files").
std::vector<std::string> validate(const Menu &menu);
/// The same for one item and what is below it, as a slice; `path` names it in
/// the messages.
std::vector<std::string> validate(const MenuItem &item, const std::string &path);

} // namespace ticktock::pieengine
