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
#include <QStringList>

namespace ceazip::core {

// Last component of a path, accepting both '/' and '\' as separators
// whatever the platform, since archive listings use either.
// PeaZip: dirExtractFileName().
QString archiveFileName(const QString &path);

// Extension of the last path component, with its leading dot (".txt"),
// or an empty string. PeaZip uses FPC's extractfileext() for this.
QString archiveFileExtension(const QString &path);

// Name of the folder an archive is extracted into, from the archive's file
// name: its archive extension is removed, along with ".tar" for
// compressed tarballs and a numeric extension for the first volume of a
// split archive ("src.tar.gz" -> "src", "big.7z.001" -> "big"). A name
// with nothing to remove gets "_extracted" appended, so the folder does not
// clash with the archive file itself.
QString extractionFolderName(const QString &archivePath);

// The pipes, sockets and devices among inputs and in the folders among
// them (links not followed), at most limit.
// followLinks: what links among inputs name counts (gzip, bzip2 and xz
// read it).
QStringList specialFiles(const QStringList &inputs, int limit = 10, bool followLinks = false);

} // namespace ceazip::core
