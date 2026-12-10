// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: ACE listings, and command lines for unace
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (compose_unace_cl,
// browse_ace) (https://github.com/peazip/PeaZip, revision a0fcc32).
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

#include "core/backends/ArchiveListing.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace ceazip::core {

QStringList aceTestArguments(const QString &archive);
// Extracting everything into outputDirectory (unace has no partial
// extraction PeaZip uses).
QStringList aceExtractArguments(const QString &archive, const QString &outputDirectory);

// The archive's items, read from its headers; invalid for archives split
// into volumes, and for headers unace could read otherwise. PeaZip lists with "unace l",
// whose 2.5 version stops with a buffer overflow on names past about 75
// characters, and pads names so trailing spaces are lost.
ArchiveListing readAceListing(const QString &archive);

// Paths unace would write outside the folder it extracts to: with a ".."
// part, absolute (unace writes those at that path), or starting with a
// drive ("C:name", written beside the archive).
QStringList unsafeAcePaths(const QList<ArchiveEntry> &entries);

} // namespace ceazip::core
