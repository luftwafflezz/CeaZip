// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: archive contents as reported by a backend
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace ceazip::core {

// One item in an archive. Fields hold what the backend printed; empty
// strings mean the backend did not report the property.
struct ArchiveEntry
{
    QString path;      // Full path inside the archive.
    QString name;      // Last path component.
    QString extension; // ".txt" style; empty for folders.
    bool isFolder = false;
    bool encrypted = false;
    std::optional<quint64> size;
    std::optional<quint64> packedSize;
    QString modified; // As printed, "YYYY-MM-DD hh:mm:ss[.fraction]".
    QString created;
    QString accessed;
    QString attributes;
    QString checksum; // CRC, or SHA-1 / checksum when no CRC is given.
    QString method;
    QString comment;
};

// Result of listing an archive.
struct ArchiveListing
{
    // False when the output had no item list at all (not an archive, wrong
    // password for encrypted headers, unreadable file...).
    bool valid = false;
    // The archive could not be listed because its headers are encrypted
    // and the password was missing or wrong: ask for one and try again.
    bool needsPassword = false;

    QString type;   // Archive format, "7z", "zip"...
    // zpaq: how many versions the archive held when listed (it grows by
    // adding them); 0 otherwise.
    int version = 0;
    QString method; // First compression method reported for the archive.
    bool encrypted = false;

    QStringList warnings;
    QStringList errors;

    QList<ArchiveEntry> entries;
    int fileCount = 0;
    int folderCount = 0;
    quint64 totalSize = 0;
    quint64 totalPackedSize = 0;
};

} // namespace ceazip::core
