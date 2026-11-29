// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Synthetic menus for the tests. They are not Tick-Tock's real pies.

#pragma once

#include "menu.h"

#include <functional>
#include <string>

namespace testmenus
{
using ticktock::pieengine::Menu;
using ticktock::pieengine::MenuItem;

/// `count` leaves named <prefix>0 ... <prefix>N-1.
inline std::vector<MenuItem> leaves(const std::string &prefix, int count)
{
    std::vector<MenuItem> out;
    for (int i = 0; i < count; ++i) {
        MenuItem m;
        m.id = prefix + std::to_string(i);
        m.label = "Item " + m.id;
        m.action.type = "test.run";
        m.action.args["id"] = m.id;
        out.push_back(m);
    }
    return out;
}

/// Three levels of eight: every slice of levels 1 and 2 is a submenu.
inline Menu deep(int width = 8, int depth = 3)
{
    std::function<std::vector<MenuItem>(const std::string &, int)> build = [&](const std::string &prefix, int level) {
        std::vector<MenuItem> items = leaves(prefix, width);
        if (level < depth) {
            for (MenuItem &m : items) {
                m.action = {};
                m.items = build(m.id + ".", level + 1);
            }
        }
        return items;
    };
    Menu menu;
    menu.root.id = "root";
    menu.root.label = "Test root";
    menu.root.items = build("", 1);
    return menu;
}

inline Menu flat(int count)
{
    Menu menu;
    menu.root.id = "flat";
    menu.root.label = "Flat";
    menu.root.items = leaves("", count);
    return menu;
}
} // namespace testmenus
