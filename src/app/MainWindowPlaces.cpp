// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the main window's bookmarks and history
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (addtobookmarks,
// populatebookmarks, the srec and srecf lists)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-09. Later changes are
// recorded in the Git history.
//
// Changed: written for Qt; bookmarks of places inside archives keep the
// folder instead of a filter.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at your
// option) any later version. See LICENSE and NOTICE for details.

#include "MainWindow.h"
#include "TextSafety.h"

#include "core/FileTypes.h"
#include "core/History.h"
#include "core/Settings.h"

#include <QAction>
#include <QDateTime>
#include <QFileInfo>
#include <QIcon>
#include <QKeySequence>
#include <QMenu>
#include <QStatusBar>
#include <QTreeWidget>

namespace ceazip::app {

namespace {

constexpr int kPathRole = Qt::UserRole;
constexpr int kIsArchiveRole = Qt::UserRole + 1;
constexpr int kIndexRole = Qt::UserRole + 2;

QTreeWidget *createPlaceList(const QString &name, QWidget *parent)
{
    auto *list = new QTreeWidget(parent);
    list->setObjectName(name);
    list->setHeaderHidden(true);
    list->setColumnCount(1);
    list->setUniformRowHeights(true);
    return list;
}

QIcon placeIcon(bool isArchive)
{
    return QIcon::fromTheme(isArchive ? QStringLiteral("package-x-generic") : QStringLiteral("folder"));
}

} // namespace

void MainWindow::createPlaceActions()
{
    // PeaZip's texts, and Ctrl+D as in file managers and browsers.
    m_addBookmarkAction = new QAction(QIcon::fromTheme(QStringLiteral("bookmark-new")),
                                      tr("Add to Bookmarks"), this);
    m_addBookmarkAction->setObjectName(QStringLiteral("addBookmark"));
    m_addBookmarkAction->setShortcut(QKeySequence(tr("Ctrl+D")));
    connect(m_addBookmarkAction, &QAction::triggered, this, &MainWindow::addBookmark);
    // The Bookmarks menu is filled when shown: the key must not wait for it.
    addAction(m_addBookmarkAction);

    m_removeBookmarkAction = new QAction(QIcon::fromTheme(QStringLiteral("bookmark-remove")),
                                         tr("Remove bookmark"), this);
    m_removeBookmarkAction->setObjectName(QStringLiteral("removeBookmark"));
    m_removeBookmarkAction->setEnabled(false);
    connect(m_removeBookmarkAction, &QAction::triggered, this, &MainWindow::removeBookmark);

    m_clearHistoryAction = new QAction(QIcon::fromTheme(QStringLiteral("edit-clear-history")),
                                       tr("Clear history"), this);
    m_clearHistoryAction->setObjectName(QStringLiteral("clearHistory"));
    connect(m_clearHistoryAction, &QAction::triggered, this, &MainWindow::clearHistory);

    m_saveHistoryAction = new QAction(tr("Save history data"), this);
    m_saveHistoryAction->setObjectName(QStringLiteral("saveHistory"));
    m_saveHistoryAction->setCheckable(true);
    m_saveHistoryAction->setChecked(m_settings.saveHistory());
    connect(m_saveHistoryAction, &QAction::toggled, this, [this](bool save) {
        m_settings.setSaveHistory(save);
        m_settings.sync();
    });
}

QWidget *MainWindow::createBookmarkList()
{
    m_bookmarkList = createPlaceList(QStringLiteral("bookmarkList"), this);
    // Remove is offered over a bookmark only, and acts on that one.
    m_bookmarkList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_bookmarkList, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QTreeWidgetItem *item = m_bookmarkList->itemAt(pos);
        if (!item)
            return;
        m_bookmarkList->setCurrentItem(item);
        QMenu menu(this);
        menu.addAction(m_removeBookmarkAction);
        menu.exec(m_bookmarkList->viewport()->mapToGlobal(pos));
    });
    auto open = [this](QTreeWidgetItem *item) {
        if (item)
            openBookmark(item->data(0, kIndexRole).toInt());
    };
    // Activation only (double-click, Enter, or a click where the desktop
    // opens items with one), as in the file list: also opening on click
    // made a double-click open twice.
    connect(m_bookmarkList, &QTreeWidget::itemActivated, this, open);
    connect(m_bookmarkList, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current) { m_removeBookmarkAction->setEnabled(current != nullptr); });
    showBookmarks();
    return m_bookmarkList;
}

QWidget *MainWindow::createHistoryList()
{
    m_historyList = createPlaceList(QStringLiteral("historyList"), this);
    m_historyList->setContextMenuPolicy(Qt::ActionsContextMenu);
    m_historyList->addAction(m_clearHistoryAction);
    auto open = [this](QTreeWidgetItem *item) {
        if (!item || item->data(0, kPathRole).isNull())
            return; // A group's heading.
        // Read first: going there may rebuild the list and delete item.
        const QString path = item->data(0, kPathRole).toString();
        if (item->data(0, kIsArchiveRole).toBool())
            openArchive(path);
        else
            navigate(core::diskLocation(path));
    };
    // Activation only, as for bookmarks: opening reorders the list, so a
    // click before the double-click's second press opened another entry.
    connect(m_historyList, &QTreeWidget::itemActivated, this, open);
    showHistory();
    return m_historyList;
}

void MainWindow::bookmarkPaths(const QStringList &paths)
{
    QStringList skipped;
    bool added = false;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        core::Bookmark bookmark;
        if (info.isDir())
            bookmark.location = core::diskLocation(info.absoluteFilePath());
        else if (core::canBrowse(path, browsePackages()))
            bookmark.location = core::archiveLocation(info.absoluteFilePath());
        else {
            skipped << info.fileName();
            continue;
        }
        added = core::addBookmark(m_bookmarks, bookmark, QDateTime::currentDateTime()) || added;
    }
    if (added) {
        saveBookmarks();
        showBookmarks();
    }
    if (!skipped.isEmpty())
        statusBar()->showMessage(tr("Only folders and archives can be bookmarked: %1.")
                                     .arg(skipped.join(QStringLiteral(", "))));
}

void MainWindow::addBookmark()
{
    core::Bookmark bookmark;
    bookmark.location = location();
    bookmark.flat = bookmark.location.isInArchive() && m_flatAction->isChecked();
    if (!core::addBookmark(m_bookmarks, bookmark, QDateTime::currentDateTime())) {
        statusBar()->showMessage(tr("%1 is bookmarked already.").arg(core::addressText(location())));
        return;
    }
    saveBookmarks();
    showBookmarks();
}

void MainWindow::removeBookmark()
{
    QTreeWidgetItem *item = m_bookmarkList->currentItem();
    if (!item)
        return;
    const int index = item->data(0, kIndexRole).toInt();
    if (index < 0 || index >= m_bookmarks.size())
        return;
    m_bookmarks.removeAt(index);
    saveBookmarks();
    showBookmarks();
}

void MainWindow::openBookmark(int index)
{
    if (index < 0 || index >= m_bookmarks.size())
        return;
    // Use counts are history data, as in PeaZip.
    if (m_settings.saveHistory()) {
        core::recordUse(m_bookmarks[index], QDateTime::currentDateTime());
        saveBookmarks();
    }
    // Copied: nothing below may change the list, but go() is long.
    const core::Bookmark bookmark = m_bookmarks.at(index);
    // Its view is for this visit, once it succeeds; the saved default stays.
    std::optional<bool> flat;
    if (bookmark.location.isInArchive())
        flat = bookmark.flat;
    go(bookmark.location, Move::Visit, QString(), flat);
}

void MainWindow::saveBookmarks()
{
    m_settings.setBookmarks(m_bookmarks);
    m_settings.sync();
}

void MainWindow::showBookmarks()
{
    m_bookmarkList->clear();
    for (int i = 0; i < m_bookmarks.size(); ++i) {
        const core::Bookmark &bookmark = m_bookmarks.at(i);
        auto *item = new QTreeWidgetItem(m_bookmarkList);
        item->setText(0, core::bookmarkName(bookmark));
        item->setIcon(0, placeIcon(bookmark.location.isInArchive()));
        QString tip = core::addressText(bookmark.location);
        if (!bookmark.description.isEmpty())
            tip += QLatin1Char('\n') + bookmark.description;
        item->setToolTip(0, plainTip(tip));
        item->setData(0, kIndexRole, i);
    }
}

void MainWindow::fillBookmarksMenu()
{
    m_bookmarksMenu->clear();
    m_bookmarksMenu->addAction(m_addBookmarkAction);
    if (m_bookmarks.isEmpty())
        return;
    m_bookmarksMenu->addSeparator();
    for (int i = 0; i < m_bookmarks.size(); ++i) {
        const core::Bookmark &bookmark = m_bookmarks.at(i);
        QAction *action = m_bookmarksMenu->addAction(placeIcon(bookmark.location.isInArchive()),
                                                     core::bookmarkName(bookmark));
        action->setToolTip(plainTip(core::addressText(bookmark.location)));
        connect(action, &QAction::triggered, this, [this, i]() { openBookmark(i); });
    }
}

void MainWindow::recordHistory()
{
    if (!m_settings.saveHistory() || m_purpose == Purpose::MenuTask)
        return;
    const core::Location here = location();
    if (here.isInArchive()) {
        const QStringList archives = core::withRecent(m_settings.recentArchives(), here.archive);
        if (archives == m_settings.recentArchives())
            return;
        m_settings.setRecentArchives(archives);
    } else {
        const QStringList folders = core::withRecent(m_settings.recentFolders(), here.folder);
        if (folders == m_settings.recentFolders())
            return;
        m_settings.setRecentFolders(folders);
    }
    m_settings.sync();
    showHistory();
}

void MainWindow::clearHistory()
{
    m_settings.setRecentArchives({});
    m_settings.setRecentFolders({});
    m_settings.sync();
    showHistory();
}

void MainWindow::showHistory()
{
    m_historyList->clear();
    auto addGroup = [this](const QString &title, const QStringList &paths, bool isArchive) {
        auto *group = new QTreeWidgetItem(m_historyList);
        group->setText(0, title);
        group->setFlags(Qt::ItemIsEnabled);
        for (const QString &path : paths) {
            // Places deleted since, as PeaZip's checkrecent drops them.
            const QFileInfo info(path);
            if (isArchive ? !info.isFile() : !info.isDir())
                continue;
            auto *item = new QTreeWidgetItem(group);
            const QString name = info.fileName();
            item->setText(0, name.isEmpty() ? path : name);
            item->setToolTip(0, plainTip(path));
            item->setIcon(0, placeIcon(isArchive));
            item->setData(0, kPathRole, path);
            item->setData(0, kIsArchiveRole, isArchive);
        }
        group->setExpanded(true);
    };
    addGroup(tr("Recent archives"), m_settings.recentArchives(), true);
    addGroup(tr("Recent folders"), m_settings.recentFolders(), false);
}

} // namespace ceazip::app
