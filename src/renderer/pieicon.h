// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QIcon>
#include <QQuickPaintedItem>
#include <qqmlregistration.h>

/// A menu item's icon for a look (PlaceholderLook; any look may use it): a
/// freedesktop icon name from the icon theme, or a file path or file: URL.
/// `valid` is false when there is no such icon, so the look shows the label
/// instead (rules 1.13, 1.14). It paints upright, filling its square.
class PieIcon : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(bool valid READ valid NOTIFY nameChanged)
public:
    explicit PieIcon(QQuickItem *parent = nullptr);
    QString name() const { return m_name; }
    void setName(const QString &name);
    bool valid() const { return !m_icon.isNull(); }
    void paint(QPainter *painter) override;
Q_SIGNALS:
    void nameChanged();

private:
    QString m_name;
    QIcon m_icon;
};
