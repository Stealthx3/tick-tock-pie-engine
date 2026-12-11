// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dimmedslices.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTimer>

#include <KConfigGroup>
#include <KSharedConfig>

using ticktock::pieengine::PieStateMachine;

namespace
{
KConfigGroup group(const KSharedConfigPtr &config)
{
    return config->group(QStringLiteral("DimmedSlices"));
}

KSharedConfigPtr open()
{
    KSharedConfigPtr config = KSharedConfig::openConfig(QStringLiteral("ticktockstaterc"), KConfig::SimpleConfig, QStandardPaths::GenericStateLocation);
    config->reparseConfiguration(); // another process may have shown its pie since
    return config;
}

QJsonArray strings(const std::vector<std::string> &list)
{
    QJsonArray out;
    for (const std::string &s : list) {
        out.append(QString::fromStdString(s));
    }
    return out;
}

// One pie's record: [{"path": [...], "ids": [...], "reasons": [...]}, ...].
QString encode(const std::vector<PieStateMachine::DimmedLevel> &levels)
{
    QJsonArray out;
    for (const PieStateMachine::DimmedLevel &level : levels) {
        out.append(QJsonObject{{QStringLiteral("path"), strings(level.path)},
                               {QStringLiteral("ids"), strings(level.ids)},
                               {QStringLiteral("reasons"), strings(level.reasons)}});
    }
    return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

QStringList toStrings(const QJsonValue &v)
{
    QStringList out;
    for (const QJsonValue &s : v.toArray()) {
        out << s.toString();
    }
    return out;
}
} // namespace

void DimmedSlices::record(const QString &pieId, const std::vector<PieStateMachine::DimmedLevel> &levels)
{
    if (pieId.isEmpty()) {
        return;
    }
    const QString value = encode(levels);
    QTimer::singleShot(0, QCoreApplication::instance(), [pieId, value] {
        // Only pies System Settings edits (they have a descriptor) are
        // previewed; other menus (context menus, a host's placeholder) are not
        // recorded.
        if (QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("tick-tock/pies/%1.json").arg(pieId)).isEmpty()) {
            return;
        }
        const KSharedConfigPtr config = open();
        KConfigGroup g = group(config);
        if (g.readEntry(pieId, QString()) == value) {
            return; // the usual case: shown as before, nothing to write
        }
        g.writeEntry(pieId, value);
        config->sync();
    });
}

QVariantMap DimmedSlices::read(const QString &pieId, const QStringList &submenuPath)
{
    const QJsonArray levels = QJsonDocument::fromJson(group(open()).readEntry(pieId, QString()).toUtf8()).array();
    for (const QJsonValue &v : levels) {
        const QJsonObject level = v.toObject();
        if (toStrings(level.value(QStringLiteral("path"))) != submenuPath) {
            continue;
        }
        const QStringList ids = toStrings(level.value(QStringLiteral("ids")));
        const QStringList reasons = toStrings(level.value(QStringLiteral("reasons")));
        QVariantMap out;
        for (qsizetype i = 0; i < ids.size(); ++i) {
            out.insert(ids.at(i), reasons.value(i));
        }
        return out;
    }
    return {};
}
