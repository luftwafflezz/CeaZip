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

#include "UpxCommand.h"

namespace ceazip::core {

QStringList upxArguments(const QString &input, const QString &output, CompressionLevel level)
{
    // PeaZip's upx levels are -1 to -9 and --best, its default; CeaZip's
    // Normal is that default, and its two higher levels upx's slower tries.
    QString switchText;
    switch (level) {
    case CompressionLevel::Store:
    case CompressionLevel::Fastest:
        switchText = QStringLiteral("-1");
        break;
    case CompressionLevel::Fast:
        switchText = QStringLiteral("-5");
        break;
    case CompressionLevel::Normal:
        switchText = QStringLiteral("--best");
        break;
    case CompressionLevel::Maximum:
        switchText = QStringLiteral("--brute");
        break;
    case CompressionLevel::Ultra:
        switchText = QStringLiteral("--ultra-brute");
        break;
    }
    return {switchText, QStringLiteral("-o"), output, QStringLiteral("--"), input};
}

} // namespace ceazip::core
