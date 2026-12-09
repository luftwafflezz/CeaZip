// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines for listing, testing and extracting with 7-Zip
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

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace ceazip::core {

// What to do when an extracted file already exists (PeaZip option
// "extopt7z"; the default, Skip, is PeaZip's default too).
enum class OverwritePolicy {
    Skip,            // -aos
    RenameExtracted, // -aou
    RenameExisting,  // -aot
    Overwrite,       // -aoa
};

struct SevenZipExtractOptions
{
    QString outputDirectory;
    // true: "x", recreate the archive's folders; false: "e", extract every
    // file directly into outputDirectory.
    bool keepPaths = true;
    OverwritePolicy overwrite = OverwritePolicy::Skip;
    // Paths inside the archive to extract; empty means everything. A
    // folder brings its contents with it.
    QStringList items;
};

// Arguments for the 7z program (without the program itself). Archive and
// item names are passed as separate arguments, so no shell quoting is
// needed; "--" ends the switches, so names that start with '-' are safe.
//
// PeaZip builds these in listun7z_do() (list) and compose_un7z_cl() (test
// and extract), as single command strings.
QStringList sevenZipListArguments(const QString &archive);
QStringList sevenZipTestArguments(const QString &archive);
QStringList sevenZipExtractArguments(const QString &archive, const SevenZipExtractOptions &options);

// Text to write to 7z's standard input. Like PeaZip's pipe mode, the
// password goes through stdin rather than the command line, so it does not
// show in process lists. With no password PeaZip sends "default": 7z only
// reads it for encrypted archives, where it fails as a wrong password
// instead of waiting forever for input.
QByteArray sevenZipPasswordInput(const QString &password);

// True when 7z's output says the password was missing or wrong.
bool sevenZipOutputReportsWrongPassword(const QString &output);

} // namespace ceazip::core
