// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the paths of the selected items, to copy
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (copypaths) and
// unitpaths.pas (https://github.com/peazip/PeaZip, revision a0fcc32).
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

#include "core/PathList.h"

namespace ceazip::core {

QStringList pathsToCopy(const QString &place, bool inArchive, const QList<PathItem> &selected)
{
    if (selected.isEmpty())
        return {place};
    QStringList lines;
    if (inArchive)
        lines << place << QString();
    for (const PathItem &item : selected) {
        if (item.isFolder && !item.path.endsWith(QLatin1Char('/')))
            lines << item.path + QLatin1Char('/');
        else
            lines << item.path;
    }
    return lines;
}

} // namespace ceazip::core
