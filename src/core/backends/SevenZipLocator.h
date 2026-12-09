// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: finding the 7-Zip program
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QString>
#include <QStringList>

namespace ceazip::core {

// Where to look for 7-Zip, in order:
//  1. the CEAZIP_7Z environment variable, if it names a program;
//  2. a "7z" folder next to the CeaZip program (the layout PeaZip uses for
//     the 7-Zip it bundles), holding 7z or 7zz;
//  3. 7zz, 7z or 7za on PATH (Debian and Ubuntu's "7zip" package installs
//     7z and 7zz, "p7zip-full" installs 7z).
// Returns an empty string when none is found.
QString findSevenZip(const QString &applicationDir);

// The candidate list used by findSevenZip(), for diagnostics.
QStringList sevenZipSearchLocations(const QString &applicationDir);

} // namespace ceazip::core
