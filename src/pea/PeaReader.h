// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: reads PEA archives: lists, tests and extracts them
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (unpea, extract2dir, check_obj, check_volume) and pea_utils.pas (pea_parse_archive_header, pea_parse_stream_header)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-10. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#pragma once

#include "pea/Checksum.h"

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace ceazip::pea {

struct PeaEntry
{
    QString storedName; // As in the archive: absolute, in the creating system's form.
    QString path; // Where it is extracted, relative, '/'-separated, no trailing '/'.
    bool folder = false;
    qint64 size = 0;
    QDateTime modified;
    quint32 attributes = 0; // DOS bits as stored.
    // Object tag: nullopt when not checked (List, NOALGO, or not reached).
    std::optional<bool> tagOk;
};

struct PeaInfo
{
    Algorithm volumeAlgorithm = Algorithm::None;
    Algorithm streamAlgorithm = Algorithm::None;
    Algorithm objectAlgorithm = Algorithm::None;
    int compression = 0; // 0 none, 1-3 (zlib levels 3, 6, 9).
    bool encrypted = false;
    QString encryption; // PeaZip's name ("EAX256"...) when encrypted.
};

enum class PeaMode { List, Test, Extract };

struct PeaOptions
{
    PeaMode mode = PeaMode::List;
    QString outputFolder; // Extract: existing folder the entries go into.
    // Encrypted archives: the password (UTF-8, as PeaZip takes it) and an
    // optional keyfile, of which the first 2048 bytes count.
    QByteArray password;
    QString keyfile;
    // Called as reading goes, with bytes read and the archive's size;
    // returning false stops.
    std::function<bool(qint64 done, qint64 total)> progress;
};

struct PeaResult
{
    PeaInfo info;
    QList<PeaEntry> entries;
    QList<std::optional<bool>> volumesOk; // Per volume read; nullopt if unchecked.
    std::optional<bool> streamOk; // nullopt if unchecked.
    QString error; // Why reading stopped, empty if it read to the end.
    bool stopped = false; // progress returned false.
    bool passwordNeeded = false; // Encrypted, and no password was given.
    bool wrongPassword = false; // The password or keyfile does not open it.

    // Read to the end, and nothing checked failed.
    bool ok() const;
};

// The volumes of an archive: name.000001.pea, name.000002.pea... as found
// from the first; any other name is a single-volume archive.
QStringList peaVolumes(const QString &archive);

PeaResult readPea(const QString &archive, const PeaOptions &options);

} // namespace ceazip::pea
