// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// JSON through Qt Core only (allowed in the core layer, KDE foundations p. 10);
// the public API stays on the C++ standard library.

#include "menuformat.h"

#include <QFile>
#include <QtGlobal>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>

#include <algorithm>

namespace ticktock::pieengine
{

namespace
{
const QSet<QString> itemKeys = {QStringLiteral("id"),
                                QStringLiteral("label"),
                                QStringLiteral("icon"),
                                QStringLiteral("description"),
                                QStringLiteral("shortcut"),
                                QStringLiteral("enabled"),
                                QStringLiteral("action"),
                                QStringLiteral("items")};
// Added in version 2: controls are slices (docs/menu-model.md, "Changes").
const QSet<QString> itemKeysV2 = {QStringLiteral("control"), QStringLiteral("checked"), QStringLiteral("busy"), QStringLiteral("accessibleDescription"), QStringLiteral("gap"), QStringLiteral("badge"), QStringLiteral("layouts"), QStringLiteral("kind"), QStringLiteral("appId"), QStringLiteral("separator"), QStringLiteral("section"), QStringLiteral("radio")};

std::string str(const QString &s)
{
    return s.toStdString();
}

bool readItem(const QJsonObject &o, const std::string &path, int version, MenuItem &item, MenuReadResult &r)
{
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (!itemKeys.contains(it.key()) && !(version >= 2 && itemKeysV2.contains(it.key()))) {
            r.warnings.push_back(path + ": unknown key \"" + str(it.key()) + "\" ignored");
        }
    }
    auto text = [&](const char *key, std::string &out) {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined()) {
            return true;
        }
        if (!v.isString()) {
            r.errors.push_back(path + ": \"" + key + "\" must be a string");
            return false;
        }
        out = str(v.toString());
        return true;
    };
    bool ok = text("id", item.id) & text("label", item.label) & text("icon", item.icon) & text("description", item.description)
        & text("shortcut", item.shortcut);

    if (const QJsonValue v = o.value(QStringLiteral("enabled")); !v.isUndefined()) {
        if (!v.isBool()) {
            r.errors.push_back(path + ": \"enabled\" must be true or false");
            ok = false;
        } else {
            item.enabled = v.toBool();
        }
    }
    if (const QJsonValue v = o.value(QStringLiteral("action")); !v.isUndefined()) {
        const QJsonObject a = v.toObject();
        if (!v.isObject() || !a.value(QStringLiteral("type")).isString()) {
            r.errors.push_back(path + ": \"action\" must be an object with a string \"type\"");
            ok = false;
        } else {
            item.action.type = str(a.value(QStringLiteral("type")).toString());
            const QJsonObject args = a.value(QStringLiteral("args")).toObject();
            for (auto it = args.begin(); it != args.end(); ++it) {
                if (!it.value().isString()) {
                    r.errors.push_back(path + ": action argument \"" + str(it.key()) + "\" must be a string");
                    ok = false;
                    continue;
                }
                item.action.args[str(it.key())] = str(it.value().toString());
            }
            if (const QJsonValue stays = a.value(QStringLiteral("stays")); !stays.isUndefined()) {
                if (!stays.isBool()) {
                    r.errors.push_back(path + ": the action's \"stays\" must be true or false");
                    ok = false;
                }
                item.action.stays = stays.toBool();
            }
        }
    }
    if (version >= 2) {
        if (const QJsonValue v = o.value(QStringLiteral("checked")); !v.isUndefined()) {
            if (!v.isBool()) {
                r.errors.push_back(path + ": \"checked\" must be true or false");
                ok = false;
            } else {
                item.checked = v.toBool();
            }
        }
        if (const QJsonValue v = o.value(QStringLiteral("accessibleDescription")); !v.isUndefined()) {
            if (!v.isString()) {
                r.errors.push_back(path + ": \"accessibleDescription\" must be a string");
                ok = false;
            } else {
                item.accessibleDescription = str(v.toString());
            }
        }
        if (const QJsonValue v = o.value(QStringLiteral("badge")); !v.isUndefined()) {
            if (!v.isString() || v.toString().size() > 4) {
                r.errors.push_back(path + ": \"badge\" must be a string of at most 4 characters");
                ok = false;
            } else {
                item.badge = str(v.toString());
            }
        }
        if (const QJsonValue v = o.value(QStringLiteral("kind")); !v.isUndefined()) {
            if (!v.isString()) {
                r.errors.push_back(path + ": \"kind\" must be a string");
                ok = false;
            } else {
                item.kind = str(v.toString());
                if (!item.kind.empty() && item.kind != "app") {
                    r.warnings.push_back(path + ": unknown kind \"" + item.kind + "\" kept, but means nothing");
                }
            }
        }
        if (const QJsonValue v = o.value(QStringLiteral("appId")); !v.isUndefined()) {
            if (!v.isString()) {
                r.errors.push_back(path + ": \"appId\" must be a string");
                ok = false;
            } else {
                item.appId = str(v.toString());
            }
        }
        for (const auto &[key, flag] : {std::pair{"separator", &item.separator}, std::pair{"radio", &item.radio}}) {
            if (const QJsonValue v = o.value(QLatin1String(key)); !v.isUndefined()) {
                if (!v.isBool()) {
                    r.errors.push_back(path + ": \"" + key + "\" must be true or false");
                    ok = false;
                } else {
                    *flag = v.toBool();
                }
            }
        }
        if (const QJsonValue v = o.value(QStringLiteral("section")); !v.isUndefined()) {
            if (!v.isString()) {
                r.errors.push_back(path + ": \"section\" must be a string");
                ok = false;
            } else {
                item.section = str(v.toString());
            }
        }
        if (const QJsonValue v = o.value(QStringLiteral("layouts")); !v.isUndefined()) {
            if (!v.isObject()) {
                r.errors.push_back(path + ": \"layouts\" must be an object");
                ok = false;
            } else {
                const QJsonObject l = v.toObject();
                for (auto it = l.begin(); it != l.end(); ++it) {
                    const bool fan = it.key() == QLatin1String("fan");
                    if (!fan && it.key() != QLatin1String("corner")) {
                        r.warnings.push_back(path + ": unknown layout \"" + str(it.key()) + "\" ignored");
                        continue;
                    }
                    std::vector<std::string> entries;
                    bool strings = it.value().isArray();
                    for (const QJsonValue &e : it.value().toArray()) {
                        strings = strings && e.isString();
                        entries.push_back(str(e.toString()));
                    }
                    if (!strings) {
                        r.errors.push_back(path + ": layout \"" + str(it.key()) + "\" must be an array of strings");
                        ok = false;
                    } else {
                        (fan ? item.layouts.fan : item.layouts.corner) = entries;
                    }
                }
            }
        }
        if (const QJsonValue v = o.value(QStringLiteral("gap")); !v.isUndefined()) {
            if (!v.isBool()) {
                r.errors.push_back(path + ": \"gap\" must be true or false");
                ok = false;
            } else {
                item.gap = v.toBool();
            }
        }
        if (const QJsonValue v = o.value(QStringLiteral("busy")); !v.isUndefined()) {
            if (!v.isBool()) {
                r.errors.push_back(path + ": \"busy\" must be true or false");
                ok = false;
            } else {
                item.busy = v.toBool();
            }
        }
        if (const QJsonValue v = o.value(QStringLiteral("control")); !v.isUndefined()) {
            const QJsonObject c = v.toObject();
            const std::string name = str(c.value(QStringLiteral("type")).toString());
            if (!v.isObject() || name.empty()) {
                r.errors.push_back(path + ": \"control\" must be an object with a \"type\", such as dial, detent-dial, flip, color-wheel, pull, reel, hub-pad, music or calendar");
                ok = false;
            } else {
                const auto type = controlTypeFromName(name);
                item.control.type = type.value_or(ControlType::Unknown);
                if (!type) {
                    // One slice this engine is too old for is no reason to
                    // open no pie at all.
                    item.control.name = name;
                    r.warnings.push_back(path + ": unknown control type \"" + name + "\"; the slice is dimmed");
                }
                const QJsonValue binding = c.value(QStringLiteral("binding"));
                if (!binding.isUndefined() && !binding.isString()) {
                    r.errors.push_back(path + ": the control's \"binding\" must be a string");
                    ok = false;
                }
                item.control.binding = str(binding.toString());
                const QJsonObject args = c.value(QStringLiteral("args")).toObject();
                for (auto it = args.begin(); it != args.end(); ++it) {
                    if (!it.value().isString()) {
                        r.errors.push_back(path + ": control argument \"" + str(it.key()) + "\" must be a string");
                        ok = false;
                        continue;
                    }
                    item.control.args[str(it.key())] = str(it.value().toString());
                }
                for (auto it = c.begin(); it != c.end(); ++it) {
                    if (it.key() != QLatin1String("type") && it.key() != QLatin1String("binding") && it.key() != QLatin1String("args")) {
                        r.warnings.push_back(path + ": unknown control key \"" + str(it.key()) + "\" ignored");
                    }
                }
            }
        }
    }
    if (const QJsonValue v = o.value(QStringLiteral("items")); !v.isUndefined()) {
        if (!v.isArray()) {
            r.errors.push_back(path + ": \"items\" must be an array");
            return false;
        }
        for (const QJsonValue &c : v.toArray()) {
            if (!c.isObject()) {
                r.errors.push_back(path + ": every entry of \"items\" must be an object");
                ok = false;
                continue;
            }
            MenuItem child;
            const QString childId = c.toObject().value(QStringLiteral("id")).toString(QStringLiteral("?"));
            ok = readItem(c.toObject(), path + "/" + str(childId), version, child, r) && ok;
            item.items.push_back(std::move(child));
        }
    }
    return ok;
}

QJsonObject writeItem(const MenuItem &item)
{
    QJsonObject o;
    if (item.gap) {
        // An empty slot: only what it is, and its id if it has one.
        o[QStringLiteral("gap")] = true;
        if (!item.id.empty()) {
            o[QStringLiteral("id")] = QString::fromStdString(item.id);
        }
        if (!item.label.empty()) {
            o[QStringLiteral("label")] = QString::fromStdString(item.label);
        }
        return o;
    }
    o[QStringLiteral("id")] = QString::fromStdString(item.id);
    o[QStringLiteral("label")] = QString::fromStdString(item.label);
    if (!item.icon.empty()) {
        o[QStringLiteral("icon")] = QString::fromStdString(item.icon);
    }
    if (!item.description.empty()) {
        o[QStringLiteral("description")] = QString::fromStdString(item.description);
    }
    if (!item.shortcut.empty()) {
        o[QStringLiteral("shortcut")] = QString::fromStdString(item.shortcut);
    }
    if (!item.enabled) {
        o[QStringLiteral("enabled")] = false;
    }
    if (!item.action.type.empty()) {
        QJsonObject a{{QStringLiteral("type"), QString::fromStdString(item.action.type)}};
        if (!item.action.args.empty()) {
            QJsonObject args;
            for (const auto &[k, v] : item.action.args) {
                args[QString::fromStdString(k)] = QString::fromStdString(v);
            }
            a[QStringLiteral("args")] = args;
        }
        if (item.action.stays) {
            a[QStringLiteral("stays")] = true;
        }
        o[QStringLiteral("action")] = a;
    }
    if (item.isControl()) {
        QJsonObject c{{QStringLiteral("type"), QString::fromStdString(item.control.type == ControlType::Unknown ? item.control.name : controlTypeName(item.control.type))}};
        if (!item.control.binding.empty()) {
            c[QStringLiteral("binding")] = QString::fromStdString(item.control.binding);
        }
        if (!item.control.args.empty()) {
            QJsonObject args;
            for (const auto &[k, v] : item.control.args) {
                args[QString::fromStdString(k)] = QString::fromStdString(v);
            }
            c[QStringLiteral("args")] = args;
        }
        o[QStringLiteral("control")] = c;
    }
    if (item.checked) {
        o[QStringLiteral("checked")] = true;
    }
    if (item.busy) {
        o[QStringLiteral("busy")] = true;
    }
    if (!item.badge.empty()) {
        o[QStringLiteral("badge")] = QString::fromStdString(item.badge);
    }
    if (!item.kind.empty()) {
        o[QStringLiteral("kind")] = QString::fromStdString(item.kind);
    }
    if (!item.appId.empty()) {
        o[QStringLiteral("appId")] = QString::fromStdString(item.appId);
    }
    if (item.separator) {
        o[QStringLiteral("separator")] = true;
    }
    if (!item.section.empty()) {
        o[QStringLiteral("section")] = QString::fromStdString(item.section);
    }
    if (item.radio) {
        o[QStringLiteral("radio")] = true;
    }
    if (item.layouts.fan || item.layouts.corner) {
        QJsonObject l;
        for (const auto &[key, list] : {std::pair{QStringLiteral("fan"), &item.layouts.fan}, std::pair{QStringLiteral("corner"), &item.layouts.corner}}) {
            if (*list) {
                QJsonArray a;
                for (const std::string &e : **list) {
                    a.append(QString::fromStdString(e));
                }
                l[key] = a;
            }
        }
        o[QStringLiteral("layouts")] = l;
    }
    if (item.accessibleDescription) {
        o[QStringLiteral("accessibleDescription")] = QString::fromStdString(*item.accessibleDescription);
    }
    if (!item.items.empty()) {
        QJsonArray items;
        for (const MenuItem &c : item.items) {
            items.append(writeItem(c));
        }
        o[QStringLiteral("items")] = items;
    }
    return o;
}
} // namespace

MenuReadResult readMenu(const std::string &json)
{
    MenuReadResult r;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(json), &err);
    if (err.error != QJsonParseError::NoError) {
        r.errors.push_back("not valid JSON: " + str(err.errorString()) + " at offset " + std::to_string(err.offset));
        return r;
    }
    const QJsonObject top = doc.object();
    if (!doc.isObject() || top.value(QStringLiteral("format")).toString() != QLatin1String(MenuFormatName)) {
        r.errors.push_back(std::string("not a menu document: \"format\" must be \"") + MenuFormatName + "\"");
        return r;
    }
    const QJsonValue version = top.value(QStringLiteral("version"));
    if (!version.isDouble() || version.toDouble() != double(version.toInt()) || version.toInt() < 1) {
        r.errors.push_back("\"version\" must be a whole number, 1 or more");
        return r;
    }
    if (version.toInt() > MenuFormatVersion) {
        r.errors.push_back("menu format version " + std::to_string(version.toInt()) + " is newer than this reader (" + std::to_string(MenuFormatVersion)
                           + "); update Tick-Tock");
        return r;
    }
    if (!top.value(QStringLiteral("menu")).isObject()) {
        r.errors.push_back("\"menu\" must be an object");
        return r;
    }
    Menu menu;
    const QJsonObject root = top.value(QStringLiteral("menu")).toObject();
    if (!readItem(root, str(root.value(QStringLiteral("id")).toString(QStringLiteral("?"))), version.toInt(), menu.root, r)) {
        return r;
    }
    for (const std::string &p : validate(menu)) {
        r.errors.push_back(p);
    }
    if (r.errors.empty()) {
        r.menu = std::move(menu);
    }
    return r;
}

MenuItemReadResult readMenuItem(const std::string &json, const std::string &path)
{
    MenuItemReadResult out;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(json), &err);
    if (err.error != QJsonParseError::NoError) {
        out.errors.push_back("not valid JSON: " + str(err.errorString()) + " at offset " + std::to_string(err.offset));
        return out;
    }
    if (!doc.isObject()) {
        out.errors.push_back(path + ": an item must be an object");
        return out;
    }
    MenuReadResult r;
    MenuItem item;
    const bool ok = readItem(doc.object(), path, MenuFormatVersion, item, r);
    out.warnings = std::move(r.warnings);
    out.errors = std::move(r.errors);
    if (ok) {
        for (const std::string &p : validate(item, path)) {
            out.errors.push_back(p);
        }
    }
    if (ok && out.errors.empty()) {
        out.item = std::move(item);
    }
    return out;
}

std::string writeMenu(const Menu &menu, bool pretty)
{
    const QJsonObject top{{QStringLiteral("format"), QLatin1String(MenuFormatName)},
                          {QStringLiteral("version"), MenuFormatVersion},
                          {QStringLiteral("menu"), writeItem(menu.root)}};
    return QJsonDocument(top).toJson(pretty ? QJsonDocument::Indented : QJsonDocument::Compact).toStdString();
}

namespace
{
// One list value as KConfig writes it: comma separated, "\\," a comma in an
// entry, and KConfig's escapes (backslash, s, t, n after a backslash).
std::vector<std::string> kconfigList(const QString &value)
{
    std::vector<std::string> out;
    QString cur;
    for (int i = 0; i < value.size(); ++i) {
        const QChar c = value.at(i);
        if (c == QLatin1Char('\\') && i + 1 < value.size()) {
            const QChar n = value.at(++i);
            cur += n == QLatin1Char('s') ? QStringLiteral(" ") : n == QLatin1Char('t') ? QStringLiteral("\t") : n == QLatin1Char('n') ? QStringLiteral("\n") : QString(n);
        } else if (c == QLatin1Char(',')) {
            out.push_back(cur.toStdString());
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.isEmpty() || !out.empty()) {
        out.push_back(cur.toStdString());
    }
    return out;
}

// One KConfig value, not a list: KConfig's escapes undone.
QString kconfigValue(const QString &value)
{
    QString out;
    for (qsizetype i = 0; i < value.size(); ++i) {
        const QChar c = value.at(i);
        if (c == QLatin1Char('\\') && i + 1 < value.size()) {
            const QChar n = value.at(++i);
            out += n == QLatin1Char('s') ? QStringLiteral(" ") : n == QLatin1Char('t') ? QStringLiteral("\t") : n == QLatin1Char('n') ? QStringLiteral("\n") : QString(n);
        } else {
            out += c;
        }
    }
    return out;
}

// The [Layouts] and [Icons][...] groups of one KConfig file, by group (as
// written between the outer brackets: "Layouts", "Icons][home"), then key to
// raw value.
using Groups = QHash<QString, QHash<QString, QString>>;
Groups readGroups(const QString &file)
{
    Groups groups;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return groups;
    }
    QString group;
    bool wanted = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            group = line.mid(1, line.size() - 2);
            wanted = group == QLatin1String("Layouts") || group.startsWith(QLatin1String("Icons]["));
            continue;
        }
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (!wanted || line.startsWith(QLatin1Char('#')) || eq <= 0) {
            continue;
        }
        const QString key = line.left(eq).trimmed();
        if (!key.endsWith(QLatin1Char(']'))) { // No locale or flagged keys.
            groups[group].insert(key, line.mid(eq + 1).trimmed());
        }
    }
    return groups;
}

/// A stored layout that places no slice ("empty" in every slot, as the Pies
/// settings page can write): it counts as not set, so the pie's default
/// applies, and the person is told in the log (audit TH-32).
bool namesNoSlice(const std::vector<std::string> &list)
{
    return std::all_of(list.begin(), list.end(), [](const std::string &e) {
        return e.empty() || e == "empty";
    });
}

/// The stored list `key` of [Layouts] (the user's file first), unless it
/// is missing, empty or places no slice; then nothing, with a warning for
/// the last.
std::optional<std::vector<std::string>> storedLayout(const std::vector<Groups> &configs, const QString &key)
{
    for (const Groups &all : configs) {
        const QHash<QString, QString> c = all.value(QStringLiteral("Layouts"));
        if (!c.contains(key)) {
            continue;
        }
        std::vector<std::string> list = kconfigList(c.value(key));
        if (list.empty()) {
            return std::nullopt;
        }
        if (namesNoSlice(list)) {
            qWarning("tick-tock-pie-engine: ticktockrc [Layouts] %s places no slice; using the pie's default (TH-32)", qPrintable(key));
            return std::nullopt;
        }
        return list;
    }
    return std::nullopt;
}

void applyLevel(MenuItem &level, const std::string &key, const std::vector<Groups> &configs, const QJsonObject *descriptor)
{
    // The person's icons (tick-tock-themes, [Icons][<pie id>]): by the item's
    // id, which for an app or folder slot is its whole layout entry.
    const QString iconGroup = QLatin1String("Icons][") + QString::fromStdString(key);
    for (MenuItem &child : level.items) {
        if (child.gap || child.id.empty()) {
            continue;
        }
        const QString id = QString::fromStdString(child.id);
        for (const Groups &c : configs) { // the user's file first
            const auto g = c.constFind(iconGroup);
            if (g != c.constEnd() && g->contains(id)) {
                const QString icon = kconfigValue(g->value(id));
                if (!icon.isEmpty()) {
                    child.icon = icon.toStdString();
                }
                break;
            }
        }
    }
    const auto stored = [&](const char *form) -> std::optional<std::vector<std::string>> {
        return storedLayout(configs, QString::fromStdString(key) + QLatin1Char('@') + QLatin1String(form));
    };
    const auto byDefault = [&](const char *field) -> std::optional<std::vector<std::string>> {
        if (!descriptor || !descriptor->value(QLatin1String(field)).isArray()) {
            return std::nullopt;
        }
        std::vector<std::string> list;
        for (const QJsonValue &e : descriptor->value(QLatin1String(field)).toArray()) {
            list.push_back(e.toString().toStdString());
        }
        return list.empty() ? std::nullopt : std::optional(list);
    };
    if (auto fan = stored("fan")) {
        level.layouts.fan = fan;
    } else if (auto d = byDefault("layoutFan")) {
        level.layouts.fan = d;
    }
    if (auto corner = stored("corner")) {
        level.layouts.corner = corner;
    } else if (auto d = byDefault("layoutCorner")) {
        level.layouts.corner = d;
    }
    for (MenuItem &child : level.items) {
        if (child.isSubmenu() && !child.id.empty()) {
            applyLevel(child, key + "." + child.id, configs, nullptr);
        }
    }
}
} // namespace

namespace
{
std::vector<Groups> readConfigs(const std::string &configFile)
{
    std::vector<Groups> configs;
    const QStringList files = configFile.empty() ? QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation, QStringLiteral("ticktockrc"))
                                                 : QStringList{QString::fromStdString(configFile)};
    for (const QString &f : files) {
        configs.push_back(readGroups(f));
    }
    return configs;
}

QJsonObject readDescriptor(const std::string &pieId, const std::string &descriptorFile)
{
    const QString path = descriptorFile.empty()
        ? QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("tick-tock/pies/%1.json").arg(QString::fromStdString(pieId)))
        : QString::fromStdString(descriptorFile);
    QJsonObject descriptor;
    if (QFile f(path); !path.isEmpty() && f.open(QIODevice::ReadOnly)) {
        descriptor = QJsonDocument::fromJson(f.readAll()).object();
    }
    return descriptor;
}
} // namespace

std::vector<std::string> pieLayout(const std::string &pieId, const std::string &configFile, const std::string &descriptorFile)
{
    if (auto list = storedLayout(readConfigs(configFile), QString::fromStdString(pieId))) {
        return *list;
    }
    std::vector<std::string> fallback;
    const QJsonObject descriptor = readDescriptor(pieId, descriptorFile);
    for (const QJsonValue &e : descriptor.value(QLatin1String("layout")).toArray()) {
        fallback.push_back(e.toString().toStdString());
    }
    return fallback;
}

void applyPieLayouts(Menu &menu, const std::string &pieId, const std::string &configFile, const std::string &descriptorFile)
{
    const std::vector<Groups> configs = readConfigs(configFile);
    const QJsonObject descriptor = readDescriptor(pieId, descriptorFile);
    applyLevel(menu.root, pieId, configs, descriptor.isEmpty() ? nullptr : &descriptor);
}

} // namespace ticktock::pieengine
