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

#pragma once

#include "core/Location.h"

#include <QDateTime>
#include <QList>
#include <QString>

#include <optional>

namespace ceazip::core {

// A bookmarked place, with the fields PeaZip keeps for it.
struct Bookmark
{
    Location location;
    bool flat = false; // Shown in flat view (inside archives).
    QString description;
    int uses = 0;
    QDateTime lastUsed;
    QDateTime created;
};

// The name shown for a bookmark: the last part of its folder, the
// archive's file name at an archive's root, "/" for the disk's root.
QString bookmarkName(const Bookmark &bookmark);

// Reads PeaZip's bookmarks.txt (see the design in
// docs/superpowers/specs/2026-12-09-bookmarks-history-design.md). probe
// tells a folder from a file for paths without a trailing '/'; a file is
// an archive bookmark when canBrowse takes it, else it is skipped (PeaZip
// also bookmarks other files; CeaZip bookmarks places). Bookmarks of
// places PeaZip names specially, or with no path, are skipped too.
QList<Bookmark> parsePeaZipBookmarks(QStringView text, const PathProbe &probe,
                                     const BrowseRule &canBrowse);
// The same from a file; nothing when it cannot be read.
std::optional<QList<Bookmark>> readPeaZipBookmarks(const QString &path, const PathProbe &probe,
                                    const BrowseRule &canBrowse);

// Adds bookmark, created at now, unless its location is bookmarked
// already. Returns whether it was added.
bool addBookmark(QList<Bookmark> &list, Bookmark bookmark, const QDateTime &now);
// Counts a use of bookmark at now.
void recordUse(Bookmark &bookmark, const QDateTime &now);

} // namespace ceazip::core
