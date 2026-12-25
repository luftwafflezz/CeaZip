// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines for zstd and brotli
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (compose_zstd_cl,
// compose_unzstd_cl, compose_brotli_cl, compose_unbrotli_cl)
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

#include "StreamCommand.h"

#include "core/backends/SevenZipListParser.h"
#include "core/backends/PeaCommand.h"
#include "core/backends/UpxCommand.h"
#include "core/backends/ZpaqCommand.h"

#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>

namespace ceazip::core {

QString streamToolName(StreamTool tool)
{
    return tool == StreamTool::Zstd ? QStringLiteral("zstd") : QStringLiteral("brotli");
}

std::optional<StreamTool> streamToolFor(const QString &path)
{
    const QString extension = QFileInfo(path).suffix().toLower();
    if (extension == QLatin1String("zst") || extension == QLatin1String("zstd")
        || extension == QLatin1String("tzst"))
        return StreamTool::Zstd;
    if (extension == QLatin1String("br"))
        return StreamTool::Brotli;
    return std::nullopt;
}

QString findStreamTool(StreamTool tool)
{
    return QStandardPaths::findExecutable(streamToolName(tool));
}

QStringList streamCompressArguments(StreamTool tool, const QString &input, const QString &output,
                                    CompressionLevel level, bool longWindow)
{
    if (tool == StreamTool::Zstd) {
        // compose_zstd_cl: all threads, quiet, the level; setarchivecomplevel's
        // Zstd levels, with 1 for Store (zstd cannot store).
        QStringList args{QStringLiteral("-T0"), QStringLiteral("-q")};
        switch (level) {
        case CompressionLevel::Store:
        case CompressionLevel::Fastest:
            args << QStringLiteral("-1");
            break;
        case CompressionLevel::Fast:
            args << QStringLiteral("-2");
            break;
        case CompressionLevel::Normal:
            args << QStringLiteral("-3");
            break;
        case CompressionLevel::Maximum:
            args << QStringLiteral("-11");
            break;
        case CompressionLevel::Ultra:
            args << QStringLiteral("--ultra") << QStringLiteral("-22");
            break;
        }
        // Repeats up to 2 GB apart; streamExtractArguments() reads it back.
        if (longWindow)
            args << QStringLiteral("--long=31");
        return args << QStringLiteral("-o") << output << QStringLiteral("--") << input;
    }
    // compose_brotli_cl, with setarchivecomplevel's Brotli levels.
    int quality = 3;
    switch (level) {
    case CompressionLevel::Store:
    case CompressionLevel::Fastest:
        quality = 0;
        break;
    case CompressionLevel::Fast:
        quality = 1;
        break;
    case CompressionLevel::Normal:
        quality = 3;
        break;
    case CompressionLevel::Maximum:
        quality = 7;
        break;
    case CompressionLevel::Ultra:
        quality = 11;
        break;
    }
    return {QStringLiteral("-q"), QString::number(quality), QStringLiteral("-o"), output,
            QStringLiteral("--"), input};
}

QStringList streamExtractArguments(StreamTool tool, const QString &archive, const QString &output)
{
    // compose_unzstd_cl / compose_unbrotli_cl; --long=31 reads what was
    // written with a long window.
    // Not quiet: zstd's reasons for refusing (a link, a file there) are
    // warnings -q hides.
    if (tool == StreamTool::Zstd)
        return {QStringLiteral("-d"), QStringLiteral("--long=31"), QStringLiteral("-o"), output,
                QStringLiteral("--"), archive};
    return {QStringLiteral("-d"), QStringLiteral("-o"), output, QStringLiteral("--"), archive};
}

QStringList streamTestArguments(StreamTool tool, const QString &archive)
{
    if (tool == StreamTool::Zstd)
        return {QStringLiteral("-t"), QStringLiteral("--long=31"), QStringLiteral("--"), archive};
    return {QStringLiteral("-t"), QStringLiteral("--"), archive};
}

QString linkTarget(const QString &path)
{
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? path : canonical;
}

QString freeNumberedPath(const QString &path, const std::function<bool(const QString &)> &exists)
{
    const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
    const qsizetype dot = path.lastIndexOf(QLatin1Char('.'));
    // A dot that starts the name is not an extension.
    const qsizetype split = dot > slash + 1 ? dot : path.size();
    for (int n = 1;; ++n) {
        const QString candidate = path.left(split) + QLatin1Char('_') + QString::number(n)
            + path.mid(split);
        if (!exists(candidate))
            return candidate;
    }
}

std::optional<StreamTool> streamToolForType(ArchiveType type)
{
    switch (type) {
    case ArchiveType::Zstd:
        return StreamTool::Zstd;
    case ArchiveType::Brotli:
        return StreamTool::Brotli;
    default:
        return std::nullopt;
    }
}

CreateCommand createArchiveCommand(const QString &sevenZip, const QString &archive,
                                   const QStringList &inputs, const SevenZipAddOptions &options)
{
    if (options.type == ArchiveType::Upx) {
        QString program = QStandardPaths::findExecutable(QStringLiteral("upx"));
        if (program.isEmpty())
            program = QStringLiteral("upx");
        return {program, upxArguments(inputs.value(0), archive, options.level)};
    }
    if (options.type == ArchiveType::Pea) {
        // The window runs its own ceazip-pea (beside it) instead.
        QString program = QStandardPaths::findExecutable(QStringLiteral("ceazip-pea"));
        if (program.isEmpty())
            program = QStringLiteral("ceazip-pea");
        return {program, peaCreateArguments(archive, inputs, options)};
    }
    if (options.type == ArchiveType::Zpaq) {
        QString program = findZpaq();
        if (program.isEmpty())
            program = QStringLiteral("zpaq");
        return {program, zpaqAddArguments(archive, inputs, options.level)};
    }
    const std::optional<StreamTool> tool = streamToolForType(options.type);
    if (!tool || inputs.size() != 1)
        return {sevenZip, sevenZipAddArguments(archive, inputs, options)};
    QString program = findStreamTool(*tool);
    if (program.isEmpty())
        program = streamToolName(*tool);
    return {program,
            streamCompressArguments(*tool, linkTarget(inputs.first()), archive, options.level,
                                    options.longWindow)};
}

CreateStages createArchiveStages(const SevenZipAddOptions &options)
{
    CreateStages stages;
    stages.tarOptions.type = ArchiveType::Tar;
    // Exclusions are for the inputs: "*.tar" must not drop the tar itself.
    stages.tarOptions.filters = options.filters;
    stages.archiveOptions = options;
    stages.archiveOptions.filters = Filters{};
    stages.archiveOptions.tarBefore = false;
    return stages;
}

QString innerTarName(const QString &archive, ArchiveType type)
{
    return withoutArchiveExtension(QFileInfo(archive).fileName(), type);
}

QString tarBeforeFolder(const QString &archive, const QStringList &inputs, const QStringList &others)
{
    auto heldByAnInput = [&inputs](const QString &folder) {
        const QString inside = linkTarget(folder) + QLatin1Char('/');
        return std::any_of(inputs.cbegin(), inputs.cend(), [&inside](const QString &input) {
            const QString target = linkTarget(input);
            return inside.startsWith(target.endsWith(QLatin1Char('/')) ? target : target + QLatin1Char('/'));
        });
    };
    const QString own = QFileInfo(archive).absolutePath();
    if (!heldByAnInput(own))
        return own;
    const auto free = std::find_if_not(others.cbegin(), others.cend(), heldByAnInput);
    return free == others.cend() ? own : *free;
}

ArchiveListing streamListing(const QString &archive)
{
    ArchiveListing listing;
    const std::optional<StreamTool> tool = streamToolFor(archive);
    QString name = QFileInfo(archive).fileName();
    const QString lower = name.toLower();
    if (lower.endsWith(QLatin1String(".tzst")))
        name = name.left(name.lastIndexOf(QLatin1Char('.'))) + QStringLiteral(".tar");
    else
        name = sevenZipStreamItemName(name);
    ArchiveEntry entry;
    entry.path = name;
    entry.name = name;
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot > 0)
        entry.extension = name.mid(dot);
    listing.entries << entry;
    listing.fileCount = 1;
    listing.valid = true;
    listing.type = tool ? streamToolName(*tool) : QString();
    return listing;
}

} // namespace ceazip::core
