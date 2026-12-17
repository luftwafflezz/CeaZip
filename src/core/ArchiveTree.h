// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: archive listings indexed by folder, for browsing
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (filter_archivecontent)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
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

#include "core/backends/ArchiveListing.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QStringView>

namespace ceazip::core {

// An archive listing indexed by folder. PeaZip filters its listing by
// folder each time; CeaZip builds this index once per listing, so moving
// between folders does no scanning.
class ArchiveTree
{
public:
    ArchiveTree() = default;
    explicit ArchiveTree(const ArchiveListing &listing);

    // The listing's entries in order, then synthetic folders for folders
    // the archive does not record (common in zip files). Listed paths stay
    // as listed, since extraction needs them; synthetic folders are spelled
    // as the first entry inside them has them ("./d" in tar, "/abs").
    const QList<ArchiveEntry> &items() const { return m_items; }
    // How many of items() come from the listing.
    int listedCount() const { return m_listedCount; }
    // Indexes of the listed items the flat view shows: all but entries for
    // the archive's root itself (".").
    const QList<int> &listedItems() const { return m_listedItems; }
    // The names 7-Zip finds items()[index] by: its path, and for a folder
    // the other spellings of it in the listing ("./d" and "d" when both
    // "./d/f1" and "d/f2" are listed), a few at most. A folder listed again
    // ("./d/" and "d/") has those of the tree's folder for it.
    QStringList spellings(int index) const;
    // False for a folder spelled more ways than spellings() keeps (or too
    // long): 7-Zip, given those, would miss some of what is in it.
    bool spelledFully(int index) const;

    // Indexes into items() of the items directly inside folder ("" is the
    // root; folder is a normalized path).
    QList<int> children(const QString &folder) const;
    bool contains(const QString &folder) const;

    // A listed path as a folder key: without a leading "/" or "./" or a
    // trailing "/".
    static QString normalized(const QString &path);

private:
    bool ensureFolder(const QString &folder);
    void spellFolders(const QList<int> &placed, const QList<int> &again);
    enum class Spelling { Added, Had, Lost };
    Spelling addSpelling(int index, QStringView spelling);

    QList<ArchiveEntry> m_items;
    int m_listedCount = 0;
    QList<int> m_listedItems;
    QHash<QString, int> m_folders;             // Folder path -> its item.
    QHash<QString, QList<int>> m_children;      // Folder path -> its items.
    qsizetype m_folderCharacters = 0;          // In the folders made.
    QList<int> m_parents;                      // Item -> its folder's item, -1 for the root.
    QList<bool> m_spelled;                     // Synthetic folder: spelled yet.
    QHash<int, QStringList> m_otherSpellings;  // Folder -> spellings after its path.
    QSet<int> m_partlySpelled;                 // Folders spellings() misses names of.
    QHash<int, int> m_sameFolder;              // Folder listed again -> the tree's.
};

} // namespace ceazip::core
