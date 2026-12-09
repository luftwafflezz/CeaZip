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

#include "launcher/ProgressParser.h"

#include <QString> // defines QStringView::toInt() inline

namespace ceazip::launcher {

namespace {

// "  42% 3 - name" -> 42; anything else -> -1.
int leadingPercentage(QStringView segment)
{
    segment = segment.trimmed();
    const qsizetype percent = segment.indexOf(QLatin1Char('%'));
    if (percent < 1 || percent > 3)
        return -1;
    bool ok = false;
    const int value = segment.left(percent).toInt(&ok);
    return (ok && value >= 0 && value <= 100) ? value : -1;
}

} // namespace

int parseSevenZipProgress(QStringView text)
{
    // updatereportl() looks at most 16000 characters back.
    constexpr qsizetype kWindow = 16000;
    if (text.size() > kWindow)
        text = text.right(kWindow);

    // Each progress update starts after the backspaces (or carriage
    // return) that erase the previous one, with the percentage first. Only
    // the start of an update is read, so a '%' in a file name that follows
    // the percentage is not mistaken for it.
    qsizetype end = text.size();
    while (end > 0) {
        qsizetype start = end - 1;
        while (start >= 0 && text.at(start) != QLatin1Char('\b')
               && text.at(start) != QLatin1Char('\r') && text.at(start) != QLatin1Char('\n'))
            --start;
        const int value = leadingPercentage(text.mid(start + 1, end - start - 1));
        if (value >= 0)
            return value;
        end = start;
    }
    return -1;
}

} // namespace ceazip::launcher
