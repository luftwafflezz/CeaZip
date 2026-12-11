// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: checking and editing file names
//
// Translated to C++/Qt 6 from PeaZip's unitinput.pas and list_utils.pas (checkfilename, cutextension)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "core/NameEdits.h"

#include <QFile>

#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <tuple>

namespace ceazip::core {

bool isValidFileName(const QString &name)
{
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral(".."))
        return false;
    for (const QChar c : name) {
        if (c.unicode() < 32)
            return false;
    }
    static const QString reserved = QStringLiteral("\\/*?<>|");
    for (const QChar c : reserved) {
        if (name.contains(c))
            return false;
    }
    return !name.contains(QStringLiteral("       "));
}

std::pair<QString, QString> splitExtension(const QString &name)
{
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    // A leading dot starts a hidden name, not an extension.
    if (dot <= 0)
        return {name, QString()};
    const QString extension = name.mid(dot);
    if (extension.contains(QLatin1Char(' ')) || extension.size() > 6)
        return {name, QString()};
    return {name.left(dot), extension};
}

namespace {

// text as its path (up to the last '/'), its name's base and extension
// (none for folders).
struct Parts
{
    QString path;
    QString base;
    QString extension;
};

Parts parts(const QString &text, bool folder)
{
    const qsizetype slash = text.lastIndexOf(QLatin1Char('/'));
    Parts p;
    p.path = text.left(slash + 1);
    const QString name = text.mid(slash + 1);
    if (folder)
        p.base = name;
    else
        std::tie(p.base, p.extension) = splitExtension(name);
    return p;
}

} // namespace

QString withTimestamp(const QString &text, bool folder, TimestampStyle style, const QDateTime &now)
{
    Parts p = parts(text, folder);
    switch (style) {
    case TimestampStyle::AfterWithTime:
        p.base += now.toString(QStringLiteral(".yyyyMMdd.hhmmss"));
        break;
    case TimestampStyle::After:
        p.base += now.toString(QStringLiteral(".yyyyMMdd"));
        break;
    case TimestampStyle::BeforeWithTime:
        p.base.prepend(now.toString(QStringLiteral("yyyyMMdd.hhmmss.")));
        break;
    case TimestampStyle::Before:
        p.base.prepend(now.toString(QStringLiteral("yyyyMMdd.")));
        break;
    }
    return p.path + p.base + p.extension;
}

QString withFolderName(const QString &text, bool folder, const QString &folderPath, bool prepend)
{
    QString dir = folderPath;
    while (dir.size() > 1 && dir.endsWith(QLatin1Char('/')))
        dir.chop(1);
    // Not for the root (PeaZip: no folder path of 3 characters or less,
    // for "C:\"; on Linux that would leave out "/ab" too).
    dir = dir.mid(dir.lastIndexOf(QLatin1Char('/')) + 1).left(128);
    if (dir.isEmpty())
        return text;
    // As PeaZip, the result is the name alone.
    const Parts p = parts(text, folder);
    const QString base = prepend ? dir + QStringLiteral(" - ") + p.base : p.base + QStringLiteral(" - ") + dir;
    return base + p.extension;
}

RenameResult renameWithoutReplacing(const QString &from, const QString &to)
{
    const QByteArray source = QFile::encodeName(from);
    const QByteArray target = QFile::encodeName(to);
    if (::renameat2(AT_FDCWD, source.constData(), AT_FDCWD, target.constData(), RENAME_NOREPLACE) == 0)
        return RenameResult::Done;
    if (errno == EEXIST)
        return RenameResult::Exists;
    // File systems without RENAME_NOREPLACE (some network and FUSE ones):
    // checked first, then renamed.
    if (errno != EINVAL && errno != ENOSYS)
        return RenameResult::Failed;
    struct stat info;
    if (::lstat(target.constData(), &info) == 0)
        return RenameResult::Exists;
    return ::rename(source.constData(), target.constData()) == 0 ? RenameResult::Done : RenameResult::Failed;
}

} // namespace ceazip::core
