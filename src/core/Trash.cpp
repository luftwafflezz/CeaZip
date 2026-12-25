// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: moving files to the trash
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/Trash.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace ceazip::core {

namespace {

// Whether the trash is there to be written to, or can be made in data.
bool usable(const QString &data)
{
    if (data.isEmpty() || !QDir().mkpath(data))
        return false;
    const QString trash = data + QStringLiteral("/Trash");
    const QFileInfo info(trash);
    if (!info.exists() && !info.isSymLink())
        return QFileInfo(data).isWritable();
    for (const QString &folder : {trash, trash + QStringLiteral("/files"), trash + QStringLiteral("/info")}) {
        const QFileInfo part(folder);
        if ((part.exists() || part.isSymLink()) && !(part.isDir() && part.isWritable()))
            return false;
    }
    return true;
}

} // namespace

bool moveToTrash(const QString &path, QString *error)
{
    if (!usable(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))) {
        if (error)
            *error = QStringLiteral("the trash folder cannot be written");
        return false;
    }
    QFile file(path);
    if (file.moveToTrash())
        return true;
    if (error)
        *error = file.errorString();
    return false;
}

} // namespace ceazip::core
