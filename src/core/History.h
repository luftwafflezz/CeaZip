// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: lists of recent archives and folders
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QStringList>

namespace ceazip::core {

// How many recent archives, and recent folders, are kept: PeaZip's
// srec1..8 and srecf1..8.
inline constexpr int kRecentMax = 8;

// list with path first: moved there if it was already in it, and the
// oldest entries dropped past max. An empty path leaves list as it is.
QStringList withRecent(QStringList list, const QString &path, int max = kRecentMax);

} // namespace ceazip::core
