// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: places the browser can show, on disk or inside an archive
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "Location.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace ceazip::core {

namespace {

QString trimmedInnerPath(const QString &folder)
{
    QString inner = QDir::cleanPath(folder);
    if (inner == QStringLiteral("."))
        return QString();
    while (inner.startsWith(QLatin1Char('/')))
        inner.remove(0, 1);
    while (inner.endsWith(QLatin1Char('/')))
        inner.chop(1);
    return inner;
}

} // namespace

Location diskLocation(const QString &folder)
{
    return Location{QString(), QDir::cleanPath(folder)};
}

Location archiveLocation(const QString &archive, const QString &folder)
{
    return Location{QDir::cleanPath(archive), trimmedInnerPath(folder)};
}

Location parent(const Location &location)
{
    if (location.isInArchive()) {
        if (location.folder.isEmpty())
            return diskLocation(QFileInfo(location.archive).path());
        const qsizetype slash = location.folder.lastIndexOf(QLatin1Char('/'));
        return archiveLocation(location.archive,
                               slash < 0 ? QString() : location.folder.left(slash));
    }
    if (location.folder == QStringLiteral("/"))
        return location;
    return diskLocation(QFileInfo(location.folder).path());
}

QString addressText(const Location &location)
{
    if (!location.isInArchive())
        return location.folder;
    if (location.folder.isEmpty())
        return location.archive;
    return location.archive + QLatin1Char('/') + location.folder;
}

std::optional<Target> parseAddress(const QString &text, const QString &homePath,
                                   const PathProbe &probe, const BrowseRule &canBrowse)
{
    // As given: a name may end in a space (the address bar trims what is
    // typed).
    QString path = text;
    if (path == QStringLiteral("~"))
        path = homePath;
    else if (path.startsWith(QStringLiteral("~/")))
        path = homePath + path.mid(1);
    if (!path.startsWith(QLatin1Char('/')))
        return std::nullopt;
    path = QDir::cleanPath(path);

    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QString current = QStringLiteral("/");
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const QString next = current == QStringLiteral("/") ? current + parts.at(i)
                                                            : current + QLatin1Char('/') + parts.at(i);
        switch (probe(next)) {
        case PathKind::Folder:
            current = next;
            break;
        case PathKind::File:
            if (canBrowse(next))
                return Target{archiveLocation(next, parts.mid(i + 1).join(QLatin1Char('/'))), QString()};
            if (i == parts.size() - 1)
                return Target{diskLocation(current), parts.at(i)};
            return std::nullopt;
        case PathKind::Missing:
            return std::nullopt;
        }
    }
    return Target{diskLocation(current), QString()};
}

PathKind probeDisk(const QString &absolutePath)
{
    const QFileInfo info(absolutePath);
    if (info.isDir())
        return PathKind::Folder;
    if (info.exists())
        return PathKind::File;
    return PathKind::Missing;
}

} // namespace ceazip::core
