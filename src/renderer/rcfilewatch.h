// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Watches one file in the user's config folder, such as ticktockrc, and says
// when it changed on disk, with or without a KConfig notification. A
// `kwriteconfig6 --notify` can exit before its notice is sent (tick-tock-table
// #117, #119), and a file copied in, synced or edited by hand sends none
// (audit LW-78). Editors and sync tools replace a file atomically (a new file
// renamed over the old), which drops it from a plain file watch, so the folder
// is watched too and the file added again whenever it is back.

#pragma once

#include <QObject>
#include <QString>

class QFileSystemWatcher;
class QTimer;

class RcFileWatch : public QObject
{
    Q_OBJECT

public:
    /// `fileName` in QStandardPaths::GenericConfigLocation.
    explicit RcFileWatch(const QString &fileName, QObject *parent = nullptr);

Q_SIGNALS:
    /// The file changed on disk (debounced: a save often comes as several
    /// events). Reparse the config and reread.
    void changed();

private:
    QString stamp() const;
    void rearm();
    QString m_path;
    QString m_stamp;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_debounce = nullptr;
};
