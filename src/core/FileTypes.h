// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: PeaZip's file types
//
// Translated to C++/Qt 6 from PeaZip's list_utils.pas (testext, testinput) and
// peach.pas (https://github.com/peazip/PeaZip, revision a0fcc32).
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

#include <QString>
#include <QStringList>

namespace ceazip::core {

// PeaZip's type code for a file, from its name: what testext() returns.
// -1 is a type PeaZip does not handle. The codes, by range:
//   0..99      archives (7z, zip, rar, tar, gz...)
//   100..199   packages and containers (cab, deb, rpm, jar, apk...)
//   200..499   disk images and file systems (iso, vhd, vmdk, ext4...)
//   500..503   files usually not handled as archives (executables,
//              office documents, epub)
//   1000..9999 formats handled by other backends (zpaq, paq, ace, arc,
//              brotli, zstd...)
//   10000      split volumes (.001, and extensions ending in "aa")
//   10001      PEA
int peazipTypeCode(const QString &path);

enum class FileTypeGroup {
    Unknown,
    Archive,
    Package,
    DiskImage,
    NotUsuallyArchive,
    OtherBackend,
    SplitVolume,
    Pea,
};

FileTypeGroup fileTypeGroup(int code);

// The program that handles a file, as PeaZip's testinput() for files.
enum class Backend {
    None,
    SevenZip, // also split volumes
    Pea,
    Paq,
    Lpaq,
    Quad, // also balz and bcm
    Ace,
    FreeArc,
    Zpaq,
    Brotli,
    Zstd,
};

Backend backendFor(const QString &path);

// Whether opening the file browses it as an archive, rather than opening
// it in its own application (PeaZip's browse-or-open-by-type rule).
// Packages and disk images are browsed only when browsePackages is set
// (PeaZip's "browse non-canonical archive types", on by default).
bool opensAsArchive(const QString &path, bool browsePackages);

// Whether CeaZip can browse the file as an archive now: it opens as one
// (opensAsArchive) and 7-Zip, zstd, brotli, zpaq or unace handles it.
bool canBrowse(const QString &path, bool browsePackages);

// "*.ext" patterns for files CeaZip opens as archives with 7-Zip, for
// file dialogs.
QStringList archiveNameFilters();

} // namespace ceazip::core
