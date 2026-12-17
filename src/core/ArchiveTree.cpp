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

#include "ArchiveTree.h"

namespace ceazip::core {

namespace {

// The folder holding a normalized path; "" for the root.
QString parentOf(const QString &key)
{
    const qsizetype slash = key.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? QString() : key.left(slash);
}

// Longer than a path Linux opens (PATH_MAX): shown whole at the top. Its
// folders would cost memory growing with the square of its depth (each
// keeps its whole path), for something no program could extract there.
constexpr qsizetype kMaxTreePath = 4096;
// And at most so many characters in all the folders' paths (each folder
// keeps its whole path): past that, entries are shown whole at the top.
constexpr qsizetype kMaxFolderCharacters = 16 * 1024 * 1024;

} // namespace

ArchiveTree::ArchiveTree(const ArchiveListing &listing)
    : m_items(listing.entries)
    , m_listedCount(int(listing.entries.size()))
{
    QList<QString> keys;
    keys.reserve(m_listedCount);
    // Folders the archive records; the first wins when one is listed twice.
    for (int i = 0; i < m_listedCount; ++i) {
        keys << normalized(m_items.at(i).path);
        if (m_items.at(i).isFolder && !keys.last().isEmpty() && !m_folders.contains(keys.last()))
            m_folders.insert(keys.last(), i);
    }
    for (int i = 0; i < m_listedCount; ++i) {
        const QString &key = keys.at(i);
        if (key.isEmpty())
            continue;
        m_listedItems.append(i);
        if (m_items.at(i).isFolder && m_folders.value(key) != i)
            continue; // A folder listed again.
        const QString parent = parentOf(key);
        if (key.size() > kMaxTreePath || !ensureFolder(parent)) {
            m_items[i].name = key;
            m_children[QString()].append(i);
            continue;
        }
        m_children[parent].append(i);
    }
}

bool ArchiveTree::ensureFolder(const QString &folder)
{
    // Up to the first that is there, then each made below its parent: a
    // loop, not a call per folder.
    QStringList missing;
    qsizetype cost = 0;
    for (QString at = folder; !at.isEmpty() && !m_folders.contains(at); at = parentOf(at)) {
        missing << at;
        cost += at.size();
    }
    if (m_folderCharacters + cost > kMaxFolderCharacters)
        return false;
    m_folderCharacters += cost;
    for (auto it = missing.crbegin(); it != missing.crend(); ++it) {
        ArchiveEntry entry;
        entry.path = *it;
        entry.name = it->mid(it->lastIndexOf(QLatin1Char('/')) + 1);
        entry.isFolder = true;
        const int index = int(m_items.size());
        m_items.append(entry);
        m_folders.insert(*it, index);
        m_children[parentOf(*it)].append(index);
    }
    return true;
}

QList<int> ArchiveTree::children(const QString &folder) const
{
    return m_children.value(folder);
}

bool ArchiveTree::contains(const QString &folder) const
{
    return folder.isEmpty() || m_folders.contains(folder);
}

QString ArchiveTree::normalized(const QString &path)
{
    QStringView key(path);
    while (key.startsWith(QLatin1Char('/')) || key.startsWith(QStringLiteral("./"))) {
        key = key.startsWith(QLatin1Char('/')) ? key.sliced(1) : key.sliced(2);
    }
    while (key.endsWith(QLatin1Char('/')))
        key.chop(1);
    // The archive's own root, as tar lists it.
    if (key == QLatin1Char('.'))
        return QString();
    return key.toString();
}

} // namespace ceazip::core
