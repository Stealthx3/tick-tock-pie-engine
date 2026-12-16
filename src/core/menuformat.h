// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Reading and writing the menu data format (docs/menu-model.md).

#pragma once

#include "menu.h"

#include <optional>
#include <string>
#include <vector>

namespace ticktock::pieengine
{

/// The format name every menu document carries.
inline constexpr const char *MenuFormatName = "org.ticktock.menu";
/// The newest format version this library reads and the one it writes.
inline constexpr int MenuFormatVersion = 2;

struct MenuReadResult {
    std::optional<Menu> menu; ///< Set when the document could be read.
    std::vector<std::string> errors; ///< Why it could not (empty on success).
    std::vector<std::string> warnings; ///< Read anyway, e.g. unknown keys.
};

/// Reads a menu document (UTF-8 JSON). Rejects other formats, newer versions
/// and menus that fail validate().
MenuReadResult readMenu(const std::string &json);

struct MenuItemReadResult {
    std::optional<MenuItem> item; ///< Set when the item could be read.
    std::vector<std::string> errors; ///< Why it could not (empty on success).
    std::vector<std::string> warnings; ///< Read anyway, e.g. unknown keys.
};

/// Reads one item, an object as in a document's `items`, by the rules of
/// MenuFormatVersion: what PieStateMachine::setItem() takes. `path` names it
/// in the messages.
MenuItemReadResult readMenuItem(const std::string &json, const std::string &path = "?");

/// Writes a menu document at MenuFormatVersion. Indented when `pretty`.
std::string writeMenu(const Menu &menu, bool pretty = true);

/// For a static pie whose slices are edited in System Settings (tick-tock-
/// themes, docs/pie-layouts.md): fills `layouts` on the menu's root and its
/// submenus, so the engine shows the person's order in whichever form the pie
/// opens. For each level it takes the stored `[Layouts]` entry of ticktockrc
/// ("<pie id>@fan", "<pie id>@corner"; a submenu "<pie id>.<submenu id>@fan"),
/// else, for the root, the descriptor's `layoutFan` and `layoutCorner`
/// (tick-tock/pies/<pie id>.json). The engine then falls back the rest of the
/// way: a corner fan follows the fan, a fan follows the items' own order,
/// which the owner builds from "<pie id>" as before. Empty files mean the
/// standard places (the first ticktockrc in the XDG config dirs that has the
/// key; the descriptor in the XDG data dirs). It first sets the icons the
/// person chose (`[Icons][<pie id>]`, a submenu `[Icons][<pie id>.<submenu
/// id>]`: item id = icon name or absolute image path; an app or folder slot is
/// keyed by its whole layout entry, so give such items that entry as id).
/// Call it whenever the menu is built, so changes written with
/// KConfig::Notify show at the next summon. Reads only; changes nothing else.
/// The full pie's slot order for `pieId` (each entry "item:<id>", an app
/// or folder entry, or "empty"): the person's stored `[Layouts] <pie id>`
/// in ticktockrc, else the descriptor's `layout`. A stored list that places
/// no slice (every slot "empty") counts as not set and logs a warning, so a
/// pie emptied in the settings page opens with its default contents (audit
/// TH-32); applyPieLayouts() treats the fan and corner lists the same way.
/// Empty when neither has one. Owners build their `items` from it.
std::vector<std::string> pieLayout(const std::string &pieId, const std::string &configFile = {}, const std::string &descriptorFile = {});

void applyPieLayouts(Menu &menu, const std::string &pieId, const std::string &configFile = {}, const std::string &descriptorFile = {});

} // namespace ticktock::pieengine
