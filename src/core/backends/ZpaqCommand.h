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

#pragma once

#include "core/backends/ArchiveListing.h"
#include "core/backends/SevenZipAddCommand.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace ceazip::core {

// The zpaq program, found on PATH; empty when it is not installed.
QString findZpaq();

QStringList zpaqListArguments(const QString &archive, int until = 0);
// until: the version listed (ArchiveListing::version), so a version added
// since, unchecked, is not read; 0 for the latest.
QStringList zpaqTestArguments(const QString &archive, int until);
// Extracting items (names as zpaq stores them; empty for everything) into
// outputDirectory, each at its path there: stored absolute names lose
// their leading "/", as zpaq does when extracting everything with -to.
QStringList zpaqExtractArguments(const QString &archive, const QString &outputDirectory,
                                 const QStringList &items, int until);
// The stored names for paths selected in the browser, whose folders the
// archive does not record lose the leading "/" of its absolute names.
// Empty when one of them cannot be passed to zpaq (it would read "-x" as
// an option, and * and ? as patterns), so none is left out unnoticed.
QStringList zpaqSelection(const QStringList &selected, const QList<ArchiveEntry> &entries);
// Creating archive from inputs (absolute paths), each stored under its own
// name, as PeaZip's relative-path extraction shows them. Selected links
// are stored as what they name, for zpaq skips links.
QStringList zpaqAddArguments(const QString &archive, const QStringList &inputs,
                             CompressionLevel level);

// Inputs naming, through links, the same file or folder as an earlier
// one: zpaq would store it once, under the earlier name.
QStringList zpaqRepeatedInputs(const QStringList &inputs);

// The listing "zpaq l" printed. Invalid when a name has a line break:
// its lines could not be told from zpaq's own.
ArchiveListing zpaqListingFromRun(const QString &output, const QString &errorOutput);
// Paths with a ".." part: zpaq extracts them outside its output folder.
QStringList unsafeZpaqPaths(const QList<ArchiveEntry> &entries);
// Whether zpaq reads the archive name as a set of parts (it has * or ?).
bool zpaqNameProblem(const QString &archive);

} // namespace ceazip::core
