// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: PeaZip's table of file types by extension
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

#include <span>
#include <string_view>

namespace ceazip::core {

// A lower-case extension, with its dot, and the code testext() gives it.
// See core/FileTypes.h for what the codes mean.
struct FileTypeEntry
{
    std::string_view extension;
    int code;
};

// Every extension listed in testext()'s case, in source order. The special
// cases (".00" after ".rar", the "[Content]" file name, and extensions
// ending in "aa") are handled by peazipTypeCode().
std::span<const FileTypeEntry> fileTypeTable();

} // namespace ceazip::core
