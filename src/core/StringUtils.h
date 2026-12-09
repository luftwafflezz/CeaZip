// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: string formatting helpers
//
// Translated to C++/Qt 6 from PeaZip's list_utils.pas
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

#include <QString>

namespace ceazip::core {

// Unit base used by niceNumber(), as PeaZip's "filesizebase" option.
enum class SizeBase {
    Binary,  // 1 KB = 1024 bytes
    Decimal, // 1 KB = 1000 bytes
    Bytes,   // no conversion: the number of bytes as is
};

// Byte count as a short human-readable string with one decimal, for
// example "512 B", "1.5 KB", "3.0 MB". PeaZip: nicenumber().
QString niceNumber(quint64 bytes, SizeBase base = SizeBase::Binary);

// Same, from a decimal string as 7-Zip prints it. A string that is not a
// number is returned unchanged.
QString niceNumber(const QString &bytes, SizeBase base = SizeBase::Binary);

} // namespace ceazip::core
