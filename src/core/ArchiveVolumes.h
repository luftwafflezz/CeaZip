// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the files a split archive is made of
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QString>
#include <QStringList>

namespace ceazip::core {

// The files of the archive that path is, or is a volume of, the one to open
// first: "a.7z.001", "a.7z.002"...; "a.part1.rar", "a.part2.rar"...;
// "a.rar", "a.r00"...; "a.zip", "a.z01"...; "a.000001.pea"... Only files on
// disk, up to the first number missing. Just path when it is not split, or
// its first volume is not there.
QStringList archiveVolumes(const QString &path);

} // namespace ceazip::core
