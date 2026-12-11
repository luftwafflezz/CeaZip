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

#pragma once

#include <QDateTime>
#include <QString>

#include <utility>

namespace ceazip::core {

// checkfilename: not empty, "." or "..", without control characters,
// path separators, * ? < > |, seven spaces in a row, or both kinds of
// quotes (names that are trouble on other systems or in scripts).
bool isValidFileName(const QString &name);

// cutextension: name's base and extension (with its dot), when the
// extension looks like one: up to 6 characters with its dot, no space.
std::pair<QString, QString> splitExtension(const QString &name);

// PeaZip's timestamp styles: .yyyymmdd.hhnnss or .yyyymmdd after the
// name (before its extension), or yyyymmdd.hhnnss. or yyyymmdd. before.
enum class TimestampStyle { AfterWithTime, After, BeforeWithTime, Before };

// apply_timestamptofilename. text may hold a path before the name;
// folders keep their whole name before the stamp.
QString withTimestamp(const QString &text, bool folder, TimestampStyle style, const QDateTime &now);

// apply_dirnametoname: "folder - name" (prepend) or "name - folder"
// (before the extension), with folderPath's own name cut to 128
// characters; text unchanged at the root.
QString withFolderName(const QString &text, bool folder, const QString &folderPath, bool prepend);

enum class RenameResult { Done, Exists, Failed };

// Renames from to to, a file or folder, unless to exists: checked and
// renamed in one step (renameat2 RENAME_NOREPLACE) where the file system
// allows it. A change of case alone works on case-insensitive disks too.
// error: errno, when Failed.
RenameResult renameWithoutReplacing(const QString &from, const QString &to, int *error = nullptr);

} // namespace ceazip::core
