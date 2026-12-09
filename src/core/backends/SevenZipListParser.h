// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: parser for 7-Zip's technical listing ("7z l -slt")
//
// Translated to C++/Qt 6 from PeaZip's peach.pas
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

#include <QString>
#include <QStringView>

namespace ceazip::core {

// Parses the standard output of "7z l -slt <archive>".
//
// PeaZip reads this output in list_slt() (items), find_7z_titles() (start
// of the item list) and the header part of find_7zl_titles() (archive type,
// method, warnings and errors). Unlike PeaZip, which writes straight into
// the main window's grid, this returns plain data for a model to show.
ArchiveListing parseSevenZipTechnicalListing(QStringView output);

// Listing from a finished "7z l -slt" run. Parses the standard output and
// adds the errors 7z wrote to standard error (where it reports archives it
// cannot open), and sets needsPassword when the password was the problem.
// The item 7-Zip names in an archive of a single stream that keeps no
// name (bzip2, xz...): the archive's file name without its extension,
// and without a volume number (".001"); ".tgz", ".tbz", ".tbz2", ".txz"
// give "<name>.tar".
QString sevenZipStreamItemName(const QString &archiveFileName);

ArchiveListing sevenZipListingFromRun(const QString &output, const QString &errorOutput);

// Splits a "Key = Value" line. Returns false for lines that are not
// properties, which separate records. PeaZip: identify_field().
bool splitSevenZipField(QStringView line, QStringView *key, QStringView *value);

} // namespace ceazip::core
