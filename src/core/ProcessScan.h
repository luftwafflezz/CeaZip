// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: running processes using a folder, read from /proc
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QList>
#include <QString>

namespace ceazip::core {

// The other running processes with a file open in folder, or working in
// it: from /proc/<pid>/fd and /proc/<pid>/cwd, symbolic links in folder's
// path followed. Those that cannot be read (of other users) are left out.
QList<qint64> pidsUsing(const QString &folder);

// Whether another running process is name: its program's file name, or
// the name /proc/<pid>/comm gives it.
bool otherProcessNamed(const QString &name);

} // namespace ceazip::core
