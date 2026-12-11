// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: deleting and secure deleting files and folders (PeaZip's WIPE)
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (wipe, wipefixed)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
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

#include "pea/RawSplit.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace ceazip::pea {

// pea WIPE's levels.
enum class WipeLevel {
    Quick, // Delete (pea's NONE and QUICK).
    Recycle, // Move to the trash.
    Zero, // Overwrite with zeros, then delete.
    One, // Overwrite with 0xFF bytes, then delete.
    VeryFast, // One pass of random data.
    Fast, // Two passes of random data.
    Medium, // Zeros, ones, one random pass; size and name masked.
    Slow, // Zeros, ones, two random passes; size and name masked.
    VerySlow, // Zeros, ones, three random passes; size and name masked.
    Header, // Random data over the first 64 KiB only.
};

QString wipeLevelName(WipeLevel level); // pea's: "VERY_FAST"...
std::optional<WipeLevel> wipeLevelNamed(const QString &name);

struct WipeResult
{
    int files = 0; // Deleted (links included).
    int folders = 0;
    QStringList failed; // "path: why", left in place.
    bool stopped = false;

    bool ok() const { return failed.isEmpty() && !stopped; }
};

// Deletes paths (folders with all they hold). Links are removed, never
// followed; files with other hard links are not overwritten (that would
// destroy them under their other names) and are left, reported.
// Overwriting happens in place, each pass flushed to the disk; on file
// systems that copy on write, or on SSDs, old blocks may survive anyway.
WipeResult wipe(const QStringList &paths, WipeLevel level, const RawProgress &progress);

} // namespace ceazip::pea
