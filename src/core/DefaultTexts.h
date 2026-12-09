// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: PeaZip's built-in English texts
//
// Translated to C++/Qt 6 from PeaZip's peach.pas and unitgwrap.pas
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
#include <QStringView>

#include <span>
#include <string_view>

namespace ceazip::core {

// Text groups, named as in language files ("=== PeaZip text group ===").
// The main program and the task window each have their own group, and a
// few keys appear in both with different English ("Done" and "Done:").
inline constexpr std::string_view kMainGroup = "PeaZip";
inline constexpr std::string_view kTaskWindowGroup = "PeaLauncher";

// One of PeaZip's interface texts: its group, the key used in language
// files ("txt_11_0_good") and its English text, in UTF-8.
struct DefaultText
{
    std::string_view group;
    std::string_view key;
    std::string_view english;
};

// Every text set by load_default_texts in peach.pas (the main program's
// group), then in unitgwrap.pas (the task window's), in source order.
std::span<const DefaultText> defaultTexts();

// English text for a key in a group, or an empty string when there is none.
QString defaultText(QStringView key, std::string_view group = kMainGroup);

} // namespace ceazip::core
