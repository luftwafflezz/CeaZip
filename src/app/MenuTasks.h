// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: what the file managers' right-click menus ask of CeaZip
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QDateTime>
#include <QObject>
#include <QStringList>

namespace ceazip::core {
class Settings;
}

namespace ceazip::app {

class MainWindow;

// Runs one task in a window that stays hidden (made with
// MainWindow::Purpose::MenuTask): only its dialogs show, and they close by
// themselves once all is well.
class MenuTasks : public QObject
{
    Q_OBJECT

public:
    // window and settings must outlive it.
    MenuTasks(MainWindow &window, const core::Settings &settings, QObject *parent = nullptr);

    // Extracts each archive beside itself, into a folder that was not there
    // before, one after the other. Volumes of one archive count once. With
    // trash, an archive extracted whole and without a warning then goes to
    // the trash, all its volumes with it; any other stays.
    void extract(const QStringList &archives, bool trash);
    // The Add to archive dialog for paths, then the task.
    void add(const QStringList &paths);

signals:
    // All done, failed or cancelled: nothing is left on screen.
    void finished();

private:
    // A file as it was before its archive was opened.
    struct Stamp
    {
        QString path;
        QDateTime modified;
        qint64 size = -1;
    };

    void next();
    void onOpened();
    void onExtracted(bool whole);
    void moveToTrash();

    MainWindow &m_window;
    const core::Settings &m_settings;
    QStringList m_waiting; // Archives still to extract.
    QList<Stamp> m_files;  // Of the archive being extracted.
    QStringList m_kept;    // Extracted, but not moved to the trash, and why.
    bool m_trash = false;
};

} // namespace ceazip::app
