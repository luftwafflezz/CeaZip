// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: lists of recent archives and folders
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "History.h"

namespace ceazip::core {

QStringList withRecent(QStringList list, const QString &path, int max)
{
    if (path.isEmpty())
        return list;
    list.removeAll(path);
    list.prepend(path);
    while (list.size() > max)
        list.removeLast();
    return list;
}

} // namespace ceazip::core
