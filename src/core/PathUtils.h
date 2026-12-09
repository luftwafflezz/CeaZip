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

#pragma once

#include <QString>

namespace ceazip::core {

// Last component of a path, accepting both '/' and '\' as separators
// whatever the platform, since archive listings use either.
// PeaZip: dirExtractFileName().
QString archiveFileName(const QString &path);

// Extension of the last path component, with its leading dot (".txt"),
// or an empty string. PeaZip uses FPC's extractfileext() for this.
QString archiveFileExtension(const QString &path);

} // namespace ceazip::core
