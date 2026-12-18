// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: running processes using a folder, read from /proc
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <sys/types.h>

namespace ceazip::core {

// The other running processes with a file open in folder, working in it,
// running a program from it or with a file in it mapped (a library): from
// /proc/<pid>/fd, cwd, exe and maps, symbolic links in folder's path
// followed. Those that cannot be read (of other users) are left out.
QList<qint64> pidsUsing(const QString &folder);

// The same for each of folders, /proc read once (it takes a while): each
// folder used, as given, with those using it; folders not used are left
// out.
QHash<QString, QList<qint64>> pidsUsing(const QStringList &folders);

// Whether another running process of this user is name: its program's file
// name, or the name /proc/<pid>/comm gives it.
bool otherProcessNamed(const QString &name);

// The same for the processes of user (by their real user id).
bool otherProcessNamed(const QString &name, uid_t user);

} // namespace ceazip::core
