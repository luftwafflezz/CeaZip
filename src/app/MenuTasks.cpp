// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: what the file managers' right-click menus ask of CeaZip
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "MenuTasks.h"

#include "MainWindow.h"

#include "core/ArchiveVolumes.h"
#include "core/Settings.h"
#include "core/Trash.h"

#include <QFileInfo>
#include <QMessageBox>
#include <QPointer>
#include <QTimer>

namespace ceazip::app {

MenuTasks::MenuTasks(MainWindow &window, const core::Settings &settings, QObject *parent)
    : QObject(parent)
    , m_window(window)
    , m_settings(settings)
{
    // Queued: the window has finished with one before the next.
    connect(&m_window, &MainWindow::archiveOpened, this, &MenuTasks::onOpened, Qt::QueuedConnection);
    connect(&m_window, &MainWindow::archiveNotOpened, this, &MenuTasks::next, Qt::QueuedConnection);
}

void MenuTasks::extract(const QStringList &archives, bool trash)
{
    m_trash = trash;
    m_waiting.clear();
    for (const QString &path : archives) {
        const QString first = core::archiveVolumes(QFileInfo(path).absoluteFilePath()).first();
        if (!m_waiting.contains(first))
            m_waiting << first;
    }
    QTimer::singleShot(0, this, &MenuTasks::next);
}

void MenuTasks::add(const QStringList &paths)
{
    QStringList inputs;
    for (const QString &path : paths) {
        const QString input = QFileInfo(path).absoluteFilePath();
        if (!inputs.contains(input))
            inputs << input;
    }
    QTimer::singleShot(0, this, [this, inputs]() {
        m_window.createArchiveOf(inputs, [self = QPointer<MenuTasks>(this)](bool) {
            if (self)
                QMetaObject::invokeMethod(self, &MenuTasks::finished, Qt::QueuedConnection);
        });
    });
}

void MenuTasks::next()
{
    m_files.clear();
    if (!m_waiting.isEmpty()) {
        const QString archive = m_waiting.takeFirst();
        for (const QString &file : core::archiveVolumes(archive)) {
            const QFileInfo info(file);
            m_files << Stamp{file, info.lastModified(), info.size()};
        }
        m_window.openArchive(archive);
        return;
    }
    if (!m_kept.isEmpty()) {
        QMessageBox::warning(nullptr, tr("Not moved to the trash"),
                             tr("These were extracted, but not moved to the trash:") + QStringLiteral("\n\n")
                                 + m_kept.join(QLatin1Char('\n')));
    }
    emit finished();
}

void MenuTasks::onOpened()
{
    const QString folder = QFileInfo(m_window.archivePath()).absolutePath();
    m_window.extractArchiveBeside(folder, [self = QPointer<MenuTasks>(this)](bool whole) {
        // From wherever the last of the task's windows went.
        if (self)
            QMetaObject::invokeMethod(self, [self, whole]() { self->onExtracted(whole); }, Qt::QueuedConnection);
    });
}

void MenuTasks::onExtracted(bool whole)
{
    // Otherwise the task's own window said what went wrong.
    if (whole && m_trash)
        moveToTrash();
    next();
}

void MenuTasks::moveToTrash()
{
    const QString name = QFileInfo(m_files.first().path).fileName();
    if (m_settings.filters().active()) {
        m_kept << tr("%1: the advanced filters are on, so some of its files may have been left out.").arg(name);
        return;
    }
    for (const Stamp &file : std::as_const(m_files)) {
        const QFileInfo info(file.path);
        if (info.lastModified() != file.modified || info.size() != file.size) {
            m_kept << tr("%1: it changed while it was extracted.").arg(name);
            return;
        }
    }
    for (const Stamp &file : std::as_const(m_files)) {
        // Never deleted instead: some disks have no trash.
        if (!core::moveToTrash(file.path))
            m_kept << tr("%1: the trash did not take it.").arg(QFileInfo(file.path).fileName());
    }
}

} // namespace ceazip::app
