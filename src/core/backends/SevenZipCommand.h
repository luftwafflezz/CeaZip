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

#include "core/backends/ArchiveListing.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <atomic>
#include <optional>

namespace ceazip::core {

// What to do when an extracted file already exists (PeaZip option
// "extopt7z"; the default, Skip, is PeaZip's default too).
enum class OverwritePolicy {
    Skip,            // -aos
    RenameExtracted, // -aou
    RenameExisting,  // -aot
    Overwrite,       // -aoa
};

// PeaZip's advanced filters (unitadvf): wildcards of the names to take
// ("include only") and to leave ("exclusion"), each through subfolders
// or not (on by default, as PeaZip's). Kept in the settings.
struct Filters
{
    bool enabled = false;
    QStringList includeOnly;
    bool includeRecursive = true;
    QStringList exclude;
    bool excludeRecursive = true;

    // Whether they change anything: on, with a pattern.
    bool active() const;
    bool operator==(const Filters &) const = default;
};

// 7-Zip's switches for them: -ir!/-i! for each pattern to include (unless
// includes is false), -xr!/-x! for each to exclude; empty lines left out.
QStringList sevenZipFilterSwitches(const Filters &filters, bool includes = true);

// Whether 7-Zip would read name as a pattern: with filters on, names lose
// -spd (under which 7-Zip matches no wildcard at all).
bool hasWildcards(const QString &name);

// Whether 7-Zip, run with args, reads its names (the archive's, inputs,
// items) as patterns: without -spd, which filters turn off.
bool sevenZipReadsPatterns(const QStringList &args);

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
    // With items, only the exclusions apply: an include adds to them.
    Filters filters;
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

// 7-Zip add arguments with the inputs read from listFile (-scsUTF-8
// @listFile, before any "--", after which it is a name).
QStringList sevenZipWithListFile(const QStringList &arguments, const QString &listFile);

// Whether path comes through a 7-Zip list file as it is: 7-Zip trims
// spaces and tabs from each line, then a pair of quotes around it.
bool sevenZipListKeeps(const QString &path);

// Names 7-Zip printed in bytes that are not UTF-8 come with U+FFFD in
// their place, which matches nothing: -i! items with one match it with
// '?' instead (with wildcards on: no -spd).
QStringList sevenZipMatchingUndecodable(const QStringList &arguments);

// What that '?' matches besides: the names listed in entries to leave out
// with -x! (cafe.txt for caf\uFFFD.txt), but not those selected or in a
// folder selected. nullopt when one cannot be named alone: it has '*', '?'
// or U+FFFD too, or holds an item selected; unnamed is then set to it.
// Quick for archives as they come, but seconds for some made so (many
// selected, much alike): cancel, when given, is looked at all along (some
// microseconds apart) and, once set, makes it return nullopt soon, with
// cancelled set (and unnamed not).
std::optional<QStringList> sevenZipLookAlikes(const QStringList &selected, const QList<ArchiveEntry> &entries,
                                              QString *unnamed, const std::atomic<bool> *cancel = nullptr,
                                              bool *cancelled = nullptr);

} // namespace ceazip::core
