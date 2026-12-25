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

#pragma once

#include "core/backends/ArchiveListing.h"
#include "core/backends/SevenZipAddCommand.h"

#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace ceazip::core {

// Programs that compress one file, run by CeaZip itself (7-Zip writes
// neither, and reads zstd only from version 24).
enum class StreamTool { Zstd, Brotli };

// The program's name ("zstd", "brotli").
QString streamToolName(StreamTool tool);
// The tool for a file by its extension (.zst, .zstd, .tzst, .br).
std::optional<StreamTool> streamToolFor(const QString &path);
// The program, found on PATH; empty when it is not installed.
QString findStreamTool(StreamTool tool);

QStringList streamCompressArguments(StreamTool tool, const QString &input, const QString &output,
                                    CompressionLevel level, bool longWindow = false);
QStringList streamExtractArguments(StreamTool tool, const QString &archive, const QString &output);
QStringList streamTestArguments(StreamTool tool, const QString &archive);

// The file path names, through links (zstd refuses a link it is given);
// path itself when it names nothing.
QString linkTarget(const QString &path);

// path, numbered as 7-Zip numbers a file it renames ("a.txt" gives
// "a_1.txt", "a_2.txt"...): the first that does not exist.
QString freeNumberedPath(const QString &path, const std::function<bool(const QString &)> &exists);

// The tool writing an archive type, if not 7-Zip.
std::optional<StreamTool> streamToolForType(ArchiveType type);

struct CreateCommand
{
    QString program;
    QStringList arguments;
};
// The command creating archive from inputs: sevenZip with its arguments,
// or zstd, brotli, zpaq or upx (found on PATH, else by name) for their types.
CreateCommand createArchiveCommand(const QString &sevenZip, const QString &archive,
                                   const QStringList &inputs, const SevenZipAddOptions &options);

// The two steps of an archive with options.tarBefore: the tar of the
// inputs, by 7-Zip, then the archive of that tar.
struct CreateStages
{
    SevenZipAddOptions tarOptions;
    SevenZipAddOptions archiveOptions;
};
CreateStages createArchiveStages(const SevenZipAddOptions &options);
// The name of the tar inside archive ("docs.tar" for "docs.tar.zst").
QString innerTarName(const QString &archive, ArchiveType type);
// The folder to keep the tar in meanwhile (in one of its own there): the
// archive's, or when an input holds that one, which would then be
// archived too, the first of others none holds.
QString tarBeforeFolder(const QString &archive, const QStringList &inputs, const QStringList &others);

// The listing of such a file, without running anything: its one item,
// named after it without the extension (".tzst" gives ".tar").
ArchiveListing streamListing(const QString &archive);

} // namespace ceazip::core
