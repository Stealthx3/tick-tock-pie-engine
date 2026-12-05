// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "pieicon.h"

#include <QFileInfo>
#include <QPainter>
#include <QUrl>

PieIcon::PieIcon(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
}

void PieIcon::setName(const QString &name)
{
    if (name == m_name) {
        return;
    }
    m_name = name;
    const QString file = name.startsWith(QLatin1String("file:")) ? QUrl(name).toLocalFile() : name;
    if (!name.isEmpty() && QFileInfo(file).isAbsolute()) {
        m_icon = QFileInfo::exists(file) ? QIcon(file) : QIcon();
    } else if (!name.isEmpty() && QIcon::hasThemeIcon(name)) {
        m_icon = QIcon::fromTheme(name);
    } else {
        m_icon = QIcon();
    }
    update();
    Q_EMIT nameChanged();
}

void PieIcon::paint(QPainter *painter)
{
    if (!m_icon.isNull()) {
        m_icon.paint(painter, boundingRect().toRect());
    }
}
