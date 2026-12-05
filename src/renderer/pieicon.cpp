// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "pieicon.h"

#include <QFileInfo>
#include <QPainter>
#include <QUrl>

PieIcon::PieIcon(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    // Icons are drawn scaled: by the bloom (from 55 %), by zoom and by a
    // flip's turn. Smooth sampling, mipmaps for the shrunken frames, and
    // antialiased painting of vector icons.
    setAntialiasing(true);
    setSmooth(true);
    setMipmap(true);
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
        painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        m_icon.paint(painter, boundingRect().toRect());
    }
}
