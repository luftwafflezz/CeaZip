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

namespace {

// How folder (normalized, with depth names) is spelled at the start of
// raw, a listed path inside it: "./d" for "d" in "./d/f".
QString spellingIn(const QString &raw, qsizetype depth)
{
    qsizetype counted = 0;
    qsizetype at = 0;
    while (at <= raw.size()) {
        qsizetype end = raw.indexOf(QLatin1Char('/'), at);
        if (end < 0)
            end = raw.size();
        const QStringView part = QStringView(raw).sliced(at, end - at);
        if (!part.isEmpty() && part != QLatin1Char('.') && ++counted == depth)
            return raw.left(end);
        at = end + 1;
    }
    return QString();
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
    for (int i = 0; i < m_listedCount; ++i) {
        const QString &key = keys.at(i);
        if (key.isEmpty())
            continue;
        m_listedItems.append(i);
        if (m_items.at(i).isFolder && m_folders.value(key) != i)
            continue; // A folder listed again.
        const QString parent = parentOf(key);
        if (key.size() > kMaxTreePath || !ensureFolder(parent, m_items.at(i).path)) {
            m_items[i].name = key;
            m_children[QString()].append(i);
            continue;
        }
        m_children[parent].append(i);
    }
}

bool ArchiveTree::ensureFolder(const QString &folder, const QString &rawChild)
{
    // Up to the first that is there, then each made below its parent: a
    // loop, not a call per folder.
    QStringList missing;
    qsizetype cost = 0;
    for (QString at = folder; !at.isEmpty() && !m_folders.contains(at); at = parentOf(at)) {
        missing << at;
        cost += 2 * at.size(); // Its key, and its path as spelled.
    }
    if (m_folderCharacters + cost > kMaxFolderCharacters)
        return false;
    m_folderCharacters += cost;
    // The depth of the last one made, the first missing below what is
    // there.
    qsizetype depth = missing.isEmpty() ? 0 : missing.last().count(QLatin1Char('/'));
    const bool asIs = rawChild == normalized(rawChild);
    for (auto it = missing.crbegin(); it != missing.crend(); ++it) {
        ArchiveEntry entry;
        // Spelled as the entry that made it has it ("./d", "/abs"): 7-Zip
        // finds it by that name only.
        entry.path = asIs ? *it : spellingIn(rawChild, ++depth);
        if (entry.path.isEmpty())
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
