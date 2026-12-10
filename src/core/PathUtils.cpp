// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: path helpers for paths inside archives
//
// Translated to C++/Qt 6 from PeaZip's list_utils.pas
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

#include "core/PathUtils.h"

namespace ceazip::core {

namespace {

qsizetype lastSeparator(const QString &path)
{
    return qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
}

} // namespace

QString archiveFileName(const QString &path)
{
    return path.mid(lastSeparator(path) + 1);
}

QString archiveFileExtension(const QString &path)
{
    const QString name = archiveFileName(path);
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    // Like extractfileext(), a name that is only an extension (".profile")
    // still counts as having one.
    return dot < 0 ? QString() : name.mid(dot);
}

namespace {

// Removes the last extension of name, if it has one that is not the whole
// name (".profile" is a name, not an extension). Returns what was removed,
// without the dot.
QString takeExtension(QString &name)
{
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0)
        return QString();
    const QString extension = name.mid(dot + 1);
    name.truncate(dot);
    return extension;
}

bool isNumber(const QString &text)
{
    if (text.isEmpty())
        return false;
    for (const QChar c : text) {
        if (!c.isDigit())
            return false;
    }
    return true;
}

} // namespace

QString extractionFolderName(const QString &archivePath)
{
    const QString name = archiveFileName(archivePath);
    QString stem = name;

    // "data.000001.pea": PEA volumes, numbered before the extension.
    if (stem.endsWith(QLatin1StringView(".000001.pea"), Qt::CaseInsensitive))
        return stem.chopped(11);

    // "big.7z.001": the volume number first, then the archive extension.
    QString removed = takeExtension(stem);
    if (isNumber(removed))
        removed = takeExtension(stem);
    // "src.tar.gz": a tarball inside a compressed stream.
    if (!removed.isEmpty() && stem.endsWith(QLatin1StringView(".tar"), Qt::CaseInsensitive))
        takeExtension(stem);

    if (stem == name)
        stem += QLatin1StringView("_extracted");
    return stem;
}

} // namespace ceazip::core
