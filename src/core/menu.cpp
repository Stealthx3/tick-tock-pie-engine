// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "menu.h"

#include <set>

namespace ticktock::pieengine
{

namespace
{
void check(const MenuItem &item, const std::string &path, std::vector<std::string> &problems)
{
    if (item.id.empty()) {
        problems.push_back(path + ": an item has no id");
    }
    if (item.label.empty()) {
        problems.push_back(path + ": no label");
    }
    if (item.isSubmenu() && !item.action.type.empty()) {
        problems.push_back(path + ": a submenu cannot also have an action");
    }
    std::set<std::string> ids;
    for (const MenuItem &child : item.items) {
        const std::string childPath = path + "/" + (child.id.empty() ? "?" : child.id);
        if (!child.id.empty() && !ids.insert(child.id).second) {
            problems.push_back(childPath + ": id used twice among its siblings");
        }
        check(child, childPath, problems);
    }
}
} // namespace

std::vector<std::string> validate(const Menu &menu)
{
    std::vector<std::string> problems;
    check(menu.root, menu.root.id.empty() ? "?" : menu.root.id, problems);
    return problems;
}

} // namespace ticktock::pieengine
