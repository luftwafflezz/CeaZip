// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines for upx
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (compose_upx_cl)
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

#include "core/backends/SevenZipAddCommand.h"

#include <QString>
#include <QStringList>

namespace ceazip::core {

// Packing the executable input into output. PeaZip packs the program in
// place (keeping a copy if asked); CeaZip writes a packed copy, so the
// program itself stays as it was.
QStringList upxArguments(const QString &input, const QString &output, CompressionLevel level);

} // namespace ceazip::core
