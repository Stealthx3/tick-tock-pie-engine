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
inline constexpr int MenuFormatVersion = 1;

struct MenuReadResult {
    std::optional<Menu> menu; ///< Set when the document could be read.
    std::vector<std::string> errors; ///< Why it could not (empty on success).
    std::vector<std::string> warnings; ///< Read anyway, e.g. unknown keys.
};

/// Reads a menu document (UTF-8 JSON). Rejects other formats, newer versions
/// and menus that fail validate().
MenuReadResult readMenu(const std::string &json);

/// Writes a menu document at MenuFormatVersion. Indented when `pretty`.
std::string writeMenu(const Menu &menu, bool pretty = true);

} // namespace ticktock::pieengine
