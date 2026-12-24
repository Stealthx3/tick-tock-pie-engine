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
    if (item.gap) {
        // An empty slot: nothing to run, open, show or turn.
        if (item.isSubmenu() || !item.action.type.empty() || item.control.type != ControlType::None || !item.shortcut.empty() || item.checked || !item.badge.empty()) {
            problems.push_back(path + ": a gap has no action, items, control, shortcut, checked state or badge");
        }
        return;
    }
    if (item.radio && item.control.type != ControlType::None) {
        problems.push_back(path + ": a radio option is a plain slice, with no control");
    }
    if (item.id.empty()) {
        problems.push_back(path + ": an item has no id");
    }
    if (item.label.empty()) {
        problems.push_back(path + ": no label");
    }
    if (item.isSubmenu() && !item.action.type.empty()) {
        problems.push_back(path + ": a submenu cannot also have an action");
    }
    if (item.action.stays && (item.action.type.empty() || item.control.type != ControlType::None)) {
        problems.push_back(path + ": only a plain slice with an action can have one that stays");
    }
    switch (item.control.type) {
    case ControlType::None:
    case ControlType::Unknown: // nothing can be said about it
        break;
    case ControlType::Music:
    case ControlType::Calendar:
        if (item.isSubmenu() || !item.action.type.empty()) {
            problems.push_back(path + ": a " + controlTypeName(item.control.type) + " control has no items and no action");
        }
        break;
    case ControlType::Reel:
        if (!item.isSubmenu()) {
            problems.push_back(path + ": a reel needs items");
        }
        break;
    case ControlType::Flip:
        if (item.isSubmenu()) {
            problems.push_back(path + ": a flip slice cannot have items");
        }
        break;
    case ControlType::Pull:
        if (item.isSubmenu() || item.action.type.empty()) {
            problems.push_back(path + ": a pull past the rim needs the action it confirms, and no items");
        }
        break;
    case ControlType::Dial:
    case ControlType::DetentDial:
    case ControlType::ColorWheel:
    case ControlType::HubPad:
        if (item.isSubmenu() || !item.action.type.empty()) {
            problems.push_back(path + ": a " + controlTypeName(item.control.type) + " has no items and no action");
        }
        if (item.control.binding.empty()) {
            problems.push_back(path + ": a " + controlTypeName(item.control.type) + " needs a binding");
        }
        break;
    }
    // Checked: a flip slice's switch is on; a plain slice is the current
    // choice of a radio group (tick-tock-timepiece's status pie, LW-38).
    // Controls in the pie's place have their own value, not a mark.
    if (item.checked && !item.isFlip() && item.control.type != ControlType::None && item.control.type != ControlType::Unknown) {
        problems.push_back(path + ": a " + controlTypeName(item.control.type) + " cannot be checked");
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

namespace
{
const std::pair<ControlType, const char *> controlNames[] = {
    {ControlType::Dial, "dial"},
    {ControlType::DetentDial, "detent-dial"},
    {ControlType::Flip, "flip"},
    {ControlType::ColorWheel, "color-wheel"},
    {ControlType::Pull, "pull"},
    {ControlType::Reel, "reel"},
    {ControlType::HubPad, "hub-pad"},
    {ControlType::Music, "music"},
    {ControlType::Calendar, "calendar"},
};
} // namespace

std::string controlTypeName(ControlType type)
{
    for (const auto &[t, name] : controlNames) {
        if (t == type) {
            return name;
        }
    }
    return {};
}

std::optional<ControlType> controlTypeFromName(const std::string &name)
{
    for (const auto &[t, n] : controlNames) {
        if (name == n) {
            return t;
        }
    }
    return std::nullopt;
}

namespace
{
/// The slots `list` gives `level`, or nothing when it names no item.
std::optional<std::vector<std::optional<std::size_t>>> slotsFrom(const MenuItem &level, const std::vector<std::string> &list)
{
    std::vector<std::optional<std::size_t>> slots;
    std::vector<bool> placed(level.items.size(), false);
    bool any = false;
    for (const std::string &entry : list) {
        std::optional<std::size_t> slot;
        if (entry.rfind("item:", 0) == 0) {
            const std::string id = entry.substr(5);
            for (std::size_t i = 0; i < level.items.size(); ++i) {
                if (!level.items[i].gap && level.items[i].id == id && !placed[i]) {
                    slot = i;
                    placed[i] = true;
                    any = true;
                    break;
                }
            }
        }
        slots.push_back(slot);
    }
    if (!any) {
        return std::nullopt;
    }
    return slots;
}
} // namespace

std::optional<std::vector<std::optional<std::size_t>>> slotOrder(const MenuItem &level, bool corner)
{
    // A corner list that names no item counts as absent: the corner then
    // follows the fan (docs/menu-model.md; audit PE-10).
    if (corner && level.layouts.corner) {
        if (auto slots = slotsFrom(level, *level.layouts.corner)) {
            return slots;
        }
    }
    return level.layouts.fan ? slotsFrom(level, *level.layouts.fan) : std::nullopt;
}

std::vector<std::string> validate(const Menu &menu)
{
    std::vector<std::string> problems;
    if (menu.root.gap) {
        problems.push_back((menu.root.id.empty() ? std::string("?") : menu.root.id) + ": the root cannot be a gap");
    }
    if (menu.root.control.type == ControlType::Unknown) {
        problems.push_back((menu.root.id.empty() ? std::string("?") : menu.root.id) + ": the root is a control of the unknown type \"" + menu.root.control.name + "\"");
    }
    check(menu.root, menu.root.id.empty() ? "?" : menu.root.id, problems);
    return problems;
}

std::vector<std::string> validate(const MenuItem &item, const std::string &path)
{
    std::vector<std::string> problems;
    check(item, path, problems);
    return problems;
}

} // namespace ticktock::pieengine
