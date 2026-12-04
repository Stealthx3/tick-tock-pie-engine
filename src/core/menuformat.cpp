// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// JSON through Qt Core only (allowed in the core layer, KDE foundations p. 10);
// the public API stays on the C++ standard library.

#include "menuformat.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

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
const QSet<QString> itemKeysV2 = {QStringLiteral("control"), QStringLiteral("checked"), QStringLiteral("busy"), QStringLiteral("accessibleDescription"), QStringLiteral("gap"), QStringLiteral("badge")};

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
            const auto type = controlTypeFromName(str(c.value(QStringLiteral("type")).toString()));
            if (!v.isObject() || !type) {
                r.errors.push_back(path + ": \"control\" must be an object whose \"type\" is dial, detent-dial, flip, color-wheel, pull, reel or hub-pad");
                ok = false;
            } else {
                item.control.type = *type;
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
        o[QStringLiteral("action")] = a;
    }
    if (item.isControl()) {
        QJsonObject c{{QStringLiteral("type"), QString::fromStdString(controlTypeName(item.control.type))}};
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

std::string writeMenu(const Menu &menu, bool pretty)
{
    const QJsonObject top{{QStringLiteral("format"), QLatin1String(MenuFormatName)},
                          {QStringLiteral("version"), MenuFormatVersion},
                          {QStringLiteral("menu"), writeItem(menu.root)}};
    return QJsonDocument(top).toJson(pretty ? QJsonDocument::Indented : QJsonDocument::Compact).toStdString();
}

} // namespace ticktock::pieengine
