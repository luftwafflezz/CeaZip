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

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <sys/stat.h>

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

QStringList specialFiles(const QStringList &inputs, int limit, bool followLinks)
{
    QStringList found;
    auto special = [](const QString &path, bool follow = false) {
        struct stat st{};
        const QByteArray name = QFile::encodeName(path);
        if ((follow ? ::stat(name.constData(), &st) : ::lstat(name.constData(), &st)) != 0)
            return false;
        return S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode) || S_ISCHR(st.st_mode) || S_ISBLK(st.st_mode);
    };
    for (const QString &input : inputs) {
        if (found.size() >= limit)
            break;
        if (special(input, followLinks)) {
            found << input;
            continue;
        }
        const QFileInfo info(input);
        if (info.isSymLink() || !info.isDir())
            continue;
        QDirIterator it(input, QDir::System | QDir::Hidden | QDir::NoDotAndDotDot | QDir::Files | QDir::Dirs,
                        QDirIterator::Subdirectories);
        while (it.hasNext() && found.size() < limit) {
            const QString path = it.next();
            if (special(path))
                found << path;
        }
    }
    return found;
}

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
    // 7-Zip puts the archive's name for a '*' in its output folder.
    stem.replace(QLatin1Char('*'), QLatin1Char('_'));
    return stem;
}

} // namespace ceazip::core
