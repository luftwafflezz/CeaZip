// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: progress percentage in 7-Zip's output
//
// Translated to C++/Qt 6 from PeaZip's unitgwrap.pas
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

#include <QStringView>

namespace ceazip::launcher {

// Finds the latest progress percentage in text 7-Zip wrote with -bsp,
// such as "\b\b\b\b 42% 3 - file.txt". Returns the percentage (0 to 100),
// or -1 when the text holds none.
//
// PeaZip: updatereportl(), which reads the three characters before each
// '%' from the end of the output. This version reads the percentage only at
// the start of each update (after the backspaces 7-Zip uses to erase the
// previous one), so a '%' inside a file name is not taken for progress.
int parseSevenZipProgress(QStringView text);

} // namespace ceazip::launcher
