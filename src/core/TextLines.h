// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: splitting text files into lines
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

#include <QList>
#include <QStringView>

namespace ceazip::core {

// The lines of a text file's contents, as Pascal's readln returns them
// after read_header(): an optional UTF-8 BOM (U+FEFF) at the start is
// dropped, lines end at "\n" or "\r\n" (not included), and a final line
// break does not start another, empty line. The views point into text.
QList<QStringView> splitTextLines(QStringView text);

} // namespace ceazip::core
