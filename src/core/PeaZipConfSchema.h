// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: layout of PeaZip's conf.txt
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

#include <span>
#include <string_view>

namespace ceazip::core {

// PeaZip reads conf.txt line by line in a fixed order (readconf_file,
// readconf_colors and readconf_defaults in peach.pas). After the theme
// block comes a run of groups: an optional blank line, a "[label]" line
// that is only a comment, and the group's value lines.
//
// Names are PeaZip's own variable names (srec[1] becomes "srec1"; the
// three "[UNUSED]" groups are "unused1" to "unused3"), so each value can
// be traced back to PeaZip's code.
struct PeaZipConfGroup
{
    std::string_view label;
    bool blankBefore;
    std::span<const std::string_view> names;
};

// The value lines before the first group, starting with the theme path.
std::span<const std::string_view> peazipConfThemeNames();

// The groups in file order; the first is "[language]".
std::span<const PeaZipConfGroup> peazipConfGroups();

} // namespace ceazip::core
