// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines and listings for zpaq
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (compose_zpaq_cl,
// compose_unzpaq_cl) (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-10. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "ZpaqCommand.h"

#include "core/PathUtils.h"
#include "core/backends/StreamCommand.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

namespace ceazip::core {

namespace {

QString withoutTrailingSlashes(QString path)
{
    while (path.size() > 1 && path.endsWith(QLatin1Char('/')))
        path.chop(1);
    return path;
}

// Whether entries hold name itself or something inside it.
bool stored(const QString &name, const QList<ArchiveEntry> &entries)
{
    const QString inside = name + QLatin1Char('/');
    for (const ArchiveEntry &entry : entries) {
        if (entry.path == name || entry.path.startsWith(inside))
            return true;
    }
    return false;
}

} // namespace

QString findZpaq()
{
    return QStandardPaths::findExecutable(QStringLiteral("zpaq"));
}

QStringList zpaqListArguments(const QString &archive)
{
    return {QStringLiteral("l"), archive};
}

QStringList zpaqTestArguments(const QString &archive)
{
    return {QStringLiteral("x"), archive, QStringLiteral("-test")};
}

QStringList zpaqExtractArguments(const QString &archive, const QString &outputDirectory,
                                 const QStringList &items)
{
    // compose_unzpaq_cl with relative paths (zpaqabsolute 0): -to the
    // output folder. Never absolute paths, which write anywhere.
    QStringList args{QStringLiteral("x"), archive};
    if (items.isEmpty())
        return args << QStringLiteral("-to") << outputDirectory;
    for (const QString &item : items)
        args << withoutTrailingSlashes(item);
    args << QStringLiteral("-to");
    for (const QString &item : items) {
        QString relative = withoutTrailingSlashes(item);
        while (relative.startsWith(QLatin1Char('/')))
            relative.remove(0, 1);
        args << outputDirectory + QLatin1Char('/') + relative;
    }
    return args;
}

QStringList zpaqSelection(const QStringList &selected, const QList<ArchiveEntry> &entries)
{
    QStringList names;
    for (const QString &path : selected) {
        if (path.startsWith(QLatin1Char('-')))
            return {};
        if (path.startsWith(QLatin1Char('/')) || stored(withoutTrailingSlashes(path), entries)) {
            names << path;
            continue;
        }
        const QString absolute = QLatin1Char('/') + withoutTrailingSlashes(path);
        if (!stored(absolute, entries))
            return {};
        names << absolute;
    }
    return names;
}

QStringList zpaqAddArguments(const QString &archive, const QStringList &inputs,
                             CompressionLevel level)
{
    // compose_zpaq_cl, with each input renamed (-to) to its own name, as
    // its comment suggests, rather than kept at its absolute path.
    QStringList args{QStringLiteral("a"), archive};
    QStringList names;
    for (const QString &input : inputs) {
        args << linkTarget(input);
        const QString name = QFileInfo(input).fileName();
        // zpaq would read "-x" as an option.
        names << (name.startsWith(QLatin1Char('-')) ? QStringLiteral("./") + name : name);
    }
    args << QStringLiteral("-to") << names;
    // PeaZip's zpaq levels are methods 1, 3, 4 and 5; CeaZip's six levels
    // take zpaq's six methods (0 only deduplicates).
    int method = 3;
    switch (level) {
    case CompressionLevel::Store:
        method = 0;
        break;
    case CompressionLevel::Fastest:
        method = 1;
        break;
    case CompressionLevel::Fast:
        method = 2;
        break;
    case CompressionLevel::Normal:
        method = 3;
        break;
    case CompressionLevel::Maximum:
        method = 4;
        break;
    case CompressionLevel::Ultra:
        method = 5;
        break;
    }
    return args << QStringLiteral("-method") << QString::number(method);
}

QStringList zpaqRepeatedInputs(const QStringList &inputs)
{
    QStringList targets;
    QStringList repeated;
    for (const QString &input : inputs) {
        const QString target = linkTarget(input);
        if (targets.contains(target))
            repeated << input;
        else
            targets << target;
    }
    return repeated;
}

ArchiveListing zpaqListingFromRun(const QString &output, const QString &errorOutput)
{
    // "- 2026-12-10 04:11:33           12 d0755 src/": date, size, five
    // characters of attributes (blank when not kept), the stored name.
    static const QRegularExpression item(QStringLiteral(
        R"(^- (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d) +(\d+) (.{5}) (.+)$)"));
    static const QRegularExpression header(QStringLiteral(R"(: \d+ versions?, )"));
    // The time zpaq took, the last thing it prints, on standard error.
    static const QRegularExpression timing(
        QStringLiteral(R"(^\d+\.\d+ seconds \((all OK|with errors)\)$)"));

    ArchiveListing listing;
    listing.type = QStringLiteral("zpaq");
    bool sawHeader = false;
    for (const QString &line :
         errorOutput.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
    {
        if (!timing.match(line.trimmed()).hasMatch())
            listing.errors << line.trimmed();
    }
    for (const QString &line : output.split(QLatin1Char('\n'))) {
        const QRegularExpressionMatch match = item.match(line);
        if (!match.hasMatch()) {
            if (line.contains(QLatin1String("zpaq error")))
                listing.errors << line.trimmed();
            else if (header.match(line).hasMatch())
                sawHeader = true;
            continue;
        }
        ArchiveEntry entry;
        entry.path = match.captured(4);
        entry.modified = match.captured(1);
        entry.attributes = match.captured(3).trimmed();
        entry.isFolder = entry.path.endsWith(QLatin1Char('/'));
        const QString bare = withoutTrailingSlashes(entry.path);
        entry.name = bare.mid(bare.lastIndexOf(QLatin1Char('/')) + 1);
        if (entry.isFolder) {
            // zpaq prints a folder's own size, not its contents'.
            ++listing.folderCount;
        } else {
            entry.extension = archiveFileExtension(entry.name);
            entry.size = match.captured(2).toULongLong();
            listing.totalSize += *entry.size;
            ++listing.fileCount;
        }
        listing.entries << entry;
    }
    listing.valid = listing.errors.isEmpty() && (sawHeader || !listing.entries.isEmpty());
    return listing;
}

QStringList unsafeZpaqPaths(const QList<ArchiveEntry> &entries)
{
    QStringList unsafe;
    for (const ArchiveEntry &entry : entries) {
        if (entry.path.split(QLatin1Char('/')).contains(QLatin1String("..")))
            unsafe << entry.path;
    }
    return unsafe;
}

bool zpaqNameProblem(const QString &archive)
{
    return archive.contains(QLatin1Char('*')) || archive.contains(QLatin1Char('?'));
}

} // namespace ceazip::core
