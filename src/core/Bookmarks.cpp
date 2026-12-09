// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: bookmarks, and reading PeaZip's bookmarks.txt
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (load_bookmarks, addtobookmarks,
// extractbookmarkname; https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-09. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "Bookmarks.h"

#include "core/TextLines.h"

#include <QFile>
#include <QFileInfo>

namespace ceazip::core {

namespace {

const QString kDateFormat = QStringLiteral("yyyy-MM-dd hh:mm:ss");

// The folder inside an archive named by an include filter: "a/b/*" is
// "a/b"; "*", "" and filters with other wildcards are the root.
QString folderFromFilter(QString filter)
{
    if (filter.endsWith(QLatin1Char('*')))
        filter.chop(1);
    while (filter.endsWith(QLatin1Char('/')))
        filter.chop(1);
    if (filter.contains(QLatin1Char('*')) || filter.contains(QLatin1Char('?')))
        return QString();
    return filter;
}

} // namespace

QString bookmarkName(const Bookmark &bookmark)
{
    const Location &place = bookmark.location;
    if (place.isInArchive()) {
        return place.folder.isEmpty() ? QFileInfo(place.archive).fileName()
                                      : place.folder.section(QLatin1Char('/'), -1);
    }
    const QString name = QFileInfo(place.folder).fileName();
    return name.isEmpty() ? place.folder : name;
}

QList<Bookmark> parsePeaZipBookmarks(QStringView text, const PathProbe &probe,
                                     const BrowseRule &canBrowse)
{
    const QList<QStringView> lines = splitTextLines(text);
    // Missing lines at the end read as empty, as Pascal's readln does.
    auto line = [&lines](qsizetype i) {
        return i < lines.size() ? lines.at(i).toString() : QString();
    };

    QList<Bookmark> list;
    for (qsizetype first = 0; first < lines.size(); first += 8) {
        const QString view = line(first);
        if (view == QStringLiteral(" "))
            break; // End of the list.
        const QString path = line(first + 1);
        if (!path.startsWith(QLatin1Char('/')))
            continue; // No path, or one of PeaZip's special places.

        Bookmark bookmark;
        if (path.endsWith(QLatin1Char('/')) || probe(path) == PathKind::Folder)
            bookmark.location = diskLocation(path);
        else if (canBrowse(path))
            bookmark.location = archiveLocation(path, folderFromFilter(line(first + 2)));
        else
            continue; // A file to open with its application, not a place.
        bookmark.flat = view == QStringLiteral("1");
        bookmark.description = line(first + 4);
        bookmark.uses = qMax(0, line(first + 5).toInt());
        bookmark.lastUsed = QDateTime::fromString(line(first + 6), kDateFormat);
        bookmark.created = QDateTime::fromString(line(first + 7), kDateFormat);
        list << bookmark;
    }
    return list;
}

std::optional<QList<Bookmark>> readPeaZipBookmarks(const QString &path, const PathProbe &probe,
                                                   const BrowseRule &canBrowse)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    return parsePeaZipBookmarks(QString::fromUtf8(file.readAll()), probe, canBrowse);
}

bool addBookmark(QList<Bookmark> &list, Bookmark bookmark, const QDateTime &now)
{
    for (const Bookmark &existing : std::as_const(list)) {
        if (existing.location == bookmark.location)
            return false;
    }
    bookmark.created = now;
    list << bookmark;
    return true;
}

void recordUse(Bookmark &bookmark, const QDateTime &now)
{
    ++bookmark.uses;
    bookmark.lastUsed = now;
}

} // namespace ceazip::core
