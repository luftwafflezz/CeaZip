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
// keeps its whole path, and its spellings): past that, entries are shown
// whole at the top.
constexpr qsizetype kMaxFolderCharacters = 16 * 1024 * 1024;
// Spellings kept for one folder ("./d", "d", "/d"...).
constexpr int kMaxSpellings = 8;

// Where each name in raw ends, empty and "." names left out: for "./d//e",
// the ends of "./d" and "./d//e".
QList<qsizetype> nameEnds(const QString &raw)
{
    QList<qsizetype> ends;
    qsizetype at = 0;
    while (at <= raw.size()) {
        qsizetype end = raw.indexOf(QLatin1Char('/'), at);
        if (end < 0)
            end = raw.size();
        const QStringView part = QStringView(raw).sliced(at, end - at);
        if (!part.isEmpty() && part != QLatin1Char('.'))
            ends << end;
        at = end + 1;
    }
    return ends;
}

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
    m_parents.fill(-1, m_listedCount);
    QList<int> placed; // In a folder of the tree.
    QList<int> again;  // Folders listed again.
    for (int i = 0; i < m_listedCount; ++i) {
        const QString &key = keys.at(i);
        if (key.isEmpty())
            continue;
        m_listedItems.append(i);
        if (m_items.at(i).isFolder && m_folders.value(key) != i) {
            // A folder listed again: the tree's folder for it, by all its
            // spellings, this one's too.
            m_sameFolder.insert(i, m_folders.value(key));
            again.append(i);
            continue;
        }
        const QString parent = parentOf(key);
        if (key.size() > kMaxTreePath || !ensureFolder(parent)) {
            m_items[i].name = key;
            m_children[QString()].append(i);
            continue;
        }
        m_children[parent].append(i);
        m_parents[i] = parent.isEmpty() ? -1 : m_folders.value(parent);
        placed.append(i);
    }
    spellFolders(placed, again);
}

bool ArchiveTree::ensureFolder(const QString &folder)
{
    // Up to the first that is there, then each made below its parent: a
    // loop, not a call per folder.
    QStringList missing;
    qsizetype cost = 0;
    for (QString at = folder; !at.isEmpty() && !m_folders.contains(at); at = parentOf(at)) {
        missing << at;
        cost += 2 * at.size(); // Its key, and its name.
    }
    if (m_folderCharacters + cost > kMaxFolderCharacters)
        return false;
    m_folderCharacters += cost;
    for (auto it = missing.crbegin(); it != missing.crend(); ++it) {
        ArchiveEntry entry;
        entry.path = *it; // Until spelled: see spellFolders().
        entry.name = it->mid(it->lastIndexOf(QLatin1Char('/')) + 1);
        entry.isFolder = true;
        const QString parent = parentOf(*it);
        const int index = int(m_items.size());
        m_items.append(entry);
        m_parents.append(parent.isEmpty() ? -1 : m_folders.value(parent));
        m_spelled.append(false);
        m_folders.insert(*it, index);
        m_children[parent].append(index);
    }
    return true;
}

void ArchiveTree::spellFolders(const QList<int> &placed, const QList<int> &again)
{
    // Each entry spells the folders above it as it has them ("./d" for
    // "./d/f"): 7-Zip finds them by those names only. One that has that
    // spelling already has it in the folders above too. A folder listed
    // again spells the tree's folder for it as well.
    for (qsizetype n = 0; n < placed.size() + again.size(); ++n) {
        const bool listedAgain = n >= placed.size();
        const int i = listedAgain ? again.at(n - placed.size()) : placed.at(n);
        const QString raw = m_items.at(i).path;
        const QList<qsizetype> ends = nameEnds(raw);
        qsizetype depth = listedAgain ? ends.size() : ends.size() - 1;
        for (int folder = listedAgain ? m_sameFolder.value(i) : m_parents.at(i); folder >= 0 && depth > 0;
             folder = m_parents.at(folder), --depth) {
            const Spelling added = addSpelling(folder, QStringView(raw).left(ends.at(depth - 1)));
            if (added == Spelling::Had)
                break;
            if (added == Spelling::Lost) {
                // Neither it nor those above may have it.
                for (int above = folder; above >= 0 && !m_partlySpelled.contains(above); above = m_parents.at(above))
                    m_partlySpelled.insert(above);
                break;
            }
        }
    }
}

ArchiveTree::Spelling ArchiveTree::addSpelling(int index, QStringView spelling)
{
    // Longer than a path Linux opens ("a/./././..."): left by its key.
    if (spelling.size() > kMaxTreePath)
        return Spelling::Lost;
    ArchiveEntry &folder = m_items[index];
    // A listed folder's own path, maybe with a '/' after it.
    QStringView own(folder.path);
    if (index < m_listedCount) {
        while (own.endsWith(QLatin1Char('/')) && own.size() > 1)
            own.chop(1);
    }
    const qsizetype cost = own == spelling ? 0 : spelling.size();
    if (index >= m_listedCount && !m_spelled.at(index - m_listedCount)) {
        if (m_folderCharacters + cost > kMaxFolderCharacters)
            return Spelling::Lost;
        m_folderCharacters += cost;
        m_spelled[index - m_listedCount] = true;
        if (cost > 0)
            folder.path = spelling.toString();
        return Spelling::Added;
    }
    if (cost == 0)
        return Spelling::Had; // And the folders above too.
    const auto others = m_otherSpellings.constFind(index);
    if (others != m_otherSpellings.cend() && others->contains(spelling))
        return Spelling::Had;
    if ((others != m_otherSpellings.cend() && others->size() + 1 >= kMaxSpellings)
        || m_folderCharacters + cost > kMaxFolderCharacters)
        return Spelling::Lost;
    m_folderCharacters += cost;
    m_otherSpellings[index].append(spelling.toString());
    return Spelling::Added;
}

QStringList ArchiveTree::spellings(int index) const
{
    const int folder = m_sameFolder.value(index, index);
    QStringList names{m_items.at(folder).path};
    names += m_otherSpellings.value(folder);
    return names;
}

bool ArchiveTree::spelledFully(int index) const
{
    return !m_partlySpelled.contains(m_sameFolder.value(index, index));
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
    // Without empty and "." names: "./a//b/." is "a/b", "." (tar's own
    // root) is "". ".." stays a name.
    if (!path.contains(QStringLiteral("//")) && !path.startsWith(QLatin1Char('/'))
        && !path.endsWith(QLatin1Char('/')) && !path.startsWith(QStringLiteral("./"))
        && !path.contains(QStringLiteral("/./")) && !path.endsWith(QStringLiteral("/.")) && path != QStringLiteral("."))
        return path; // The usual case, as it is.
    QString key;
    key.reserve(path.size());
    for (const QStringView part : QStringView(path).split(QLatin1Char('/'))) {
        if (part.isEmpty() || part == QLatin1Char('.'))
            continue;
        if (!key.isEmpty())
            key += QLatin1Char('/');
        key += part;
    }
    return key;
}


} // namespace ceazip::core
