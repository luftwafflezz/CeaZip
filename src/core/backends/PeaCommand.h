// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines for ceazip-pea creating PEA archives
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (the PEA branch of compose_archive_cl)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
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

// ceazip-pea's arguments creating archive (ending ".pea") from inputs, with
// PeaZip's default checks: SHA3-256 volumes, CRC32 objects, a RIPEMD-160
// stream, or SRIATS encryption with the password on standard input.
QStringList peaCreateArguments(const QString &archive, const QStringList &inputs,
                               const SevenZipAddOptions &options);

// The first file written for archive ("name.pea"): itself, or
// "name.000001.pea" when split.
QString peaFirstVolume(const QString &archive, bool split);

} // namespace ceazip::core
