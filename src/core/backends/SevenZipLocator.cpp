// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: finding the 7-Zip program
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/SevenZipLocator.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace ceazip::core {

namespace {

const QStringList &programNames()
{
    static const QStringList names{QStringLiteral("7zz"), QStringLiteral("7z"),
                                   QStringLiteral("7za")};
    return names;
}

bool isExecutableFile(const QString &path)
{
    const QFileInfo info(path);
    return info.isFile() && info.isExecutable();
}

} // namespace

QStringList sevenZipSearchLocations(const QString &applicationDir)
{
    QStringList locations;
    const QString env = qEnvironmentVariable("CEAZIP_7Z");
    if (!env.isEmpty())
        locations << env;
    if (!applicationDir.isEmpty()) {
        const QDir bundled(QDir(applicationDir).filePath(QStringLiteral("7z")));
        for (const QString &name : programNames())
            locations << bundled.filePath(name);
    }
    for (const QString &name : programNames()) {
        const QString onPath = QStandardPaths::findExecutable(name);
        if (!onPath.isEmpty())
            locations << onPath;
    }
    locations.removeDuplicates();
    return locations;
}

QString findSevenZip(const QString &applicationDir)
{
    for (const QString &candidate : sevenZipSearchLocations(applicationDir)) {
        if (isExecutableFile(candidate))
            return QDir::cleanPath(candidate);
    }
    return QString();
}

} // namespace ceazip::core
