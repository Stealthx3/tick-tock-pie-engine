// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The menu model: what a pie shows, independent of how it is drawn or driven.
// The shared data format for it is documented in docs/menu-model.md; this
// project owns it, and changes go through a pull request reviewed by
// tick-tock-shell (CLAUDE.md, "Shared interfaces").

#pragma once

#include <map>
#include <string>
#include <vector>

namespace ticktock::pieengine
{

/// What selecting a leaf asks the host to do. The engine never runs actions;
/// it reports the chosen item, and the host reads `type` and `args`.
struct Action {
    std::string type; ///< For example "window.activate". Empty: no action.
    std::map<std::string, std::string> args;

    bool operator==(const Action &) const = default;
};

/// One slice, or the root of a menu. An item with `items` is a submenu.
struct MenuItem {
    std::string id; ///< Stable among its siblings (rule 2.31): slices keep their place by id.
    std::string label; ///< Name shown in the hub while aimed (rule 1.3).
    std::string icon; ///< Freedesktop icon name; empty when text is the fallback (rules 1.13, 1.14).
    std::string description; ///< The hub's line of metadata (rule 1.3).
    std::string shortcut; ///< Key combination that quick-selects it, e.g. "Ctrl+X" (rule 2.35).
    bool enabled = true; ///< false: stays in its slot, dimmed (rules 2.28, 2.30).
    Action action;
    std::vector<MenuItem> items;

    bool isSubmenu() const
    {
        return !items.empty();
    }
    bool operator==(const MenuItem &) const = default;
};

/// A whole menu: its root names what the pie was summoned on (rule 1.3), and
/// the root's items are the first level of slices, clockwise from the top.
struct Menu {
    MenuItem root;

    bool operator==(const Menu &) const = default;
};

/// Checks the rules the format promises; returns one message per problem,
/// each naming the item by its id path (for example "home/apps/files").
std::vector<std::string> validate(const Menu &menu);

} // namespace ticktock::pieengine
