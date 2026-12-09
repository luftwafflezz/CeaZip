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

#include "core/StringUtils.h"

#include <array>

namespace ceazip::core {

QString niceNumber(quint64 bytes, SizeBase base)
{
    if (base == SizeBase::Bytes)
        return QString::number(bytes);

    const quint64 bs = (base == SizeBase::Binary) ? 1024 : 1000;
    if (bytes < bs)
        return QString::number(bytes) + QStringLiteral(" B");

    // nicenumber() repeats the same step for KB, MB, GB and TB; anything
    // from 1 TB up is shown in TB.
    static constexpr std::array<const char *, 4> units = {"KB", "MB", "GB", "TB"};
    quint64 divisor = bs;
    std::size_t unit = 0;
    while (unit + 1 < units.size() && bytes >= divisor * bs) {
        divisor *= bs;
        ++unit;
    }
    const quint64 ints = bytes / divisor;
    // PeaZip computes (fs * 10) div unit, which overflows for sizes near
    // 2^64; dividing first keeps the same result without overflow.
    const quint64 decs = ((bytes % divisor) * 10) / divisor;
    return QStringLiteral("%1.%2 %3")
        .arg(QString::number(ints), QString::number(decs), QString::fromLatin1(units[unit]));
}

QString niceNumber(const QString &bytes, SizeBase base)
{
    bool ok = false;
    const quint64 value = bytes.toULongLong(&ok);
    if (!ok)
        return bytes;
    return niceNumber(value, base);
}

} // namespace ceazip::core
