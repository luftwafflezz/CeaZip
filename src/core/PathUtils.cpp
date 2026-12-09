// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: path helpers for paths inside archives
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

#include "core/PathUtils.h"

namespace ceazip::core {

namespace {

qsizetype lastSeparator(const QString &path)
{
    return qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
}

} // namespace

QString archiveFileName(const QString &path)
{
    return path.mid(lastSeparator(path) + 1);
}

QString archiveFileExtension(const QString &path)
{
    const QString name = archiveFileName(path);
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    // Like extractfileext(), a name that is only an extension (".profile")
    // still counts as having one.
    return dot < 0 ? QString() : name.mid(dot);
}

} // namespace ceazip::core
