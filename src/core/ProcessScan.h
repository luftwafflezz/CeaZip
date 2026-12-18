// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: running processes using a folder, read from /proc
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QList>
#include <QString>

#include <sys/types.h>

namespace ceazip::core {

// The other running processes with a file open in folder, working in it,
// running a program from it or with a file in it mapped (a library): from
// /proc/<pid>/fd, cwd, exe and maps, symbolic links in folder's path
// followed. Those that cannot be read (of other users) are left out.
QList<qint64> pidsUsing(const QString &folder);

// Whether another running process of this user is name: its program's file
// name, or the name /proc/<pid>/comm gives it.
bool otherProcessNamed(const QString &name);

// The same for the processes of user (by their real user id).
bool otherProcessNamed(const QString &name, uid_t user);

} // namespace ceazip::core
