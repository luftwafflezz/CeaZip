// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: moving files to the trash
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QString>

namespace ceazip::core {

// QFile::moveToTrash(), but false, the file left where it is, when the home
// trash cannot be had: Qt (6.4 at least) then "trashes" the file to a
// "files" folder in whatever folder CeaZip was started from, and says true.
// Makes ~/.local/share when it is missing, which Qt does not.
// error, when given, is set to why not.
bool moveToTrash(const QString &path, QString *error = nullptr);

} // namespace ceazip::core
