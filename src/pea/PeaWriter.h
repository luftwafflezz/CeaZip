// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: writes PEA archives
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (pea_procedure, expand_inputlist, write2chunks, compress_file, nocompress_file, write_obj_check, write_eoa, write_auth, write_volume_check) and pea_utils.pas (pea_archive_hdr, pea_stream_hdr, get_OS, get_CPUe)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#pragma once

#include "pea/Checksum.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>

namespace ceazip::pea {

struct PeaWriteOptions
{
    // Path and name without ".pea": name.pea, or name.000001.pea... when
    // split. Existing volumes are not overwritten.
    QString archive;
    QStringList inputs; // Files and folders (folders with all they hold).
    qint64 volumeSize = 0; // Bytes per volume, tag included; 0 for one.
    int compression = 2; // 0 none, 1-3 zlib levels 3, 6, 9.
    Algorithm volumeAlgorithm = Algorithm::Crc32;
    Algorithm objectAlgorithm = Algorithm::Crc32;
    Algorithm streamAlgorithm = Algorithm::Crc32; // When not encrypted.
    // PeaZip's name ("EAX256", "TRIATS"...), empty for none; then password
    // (UTF-8) is needed, and the keyfile's first 2048 bytes are used too.
    QString encryption;
    int multiplier = 0; // Cascades: iteration multiplier, 0-255.
    QByteArray password;
    QString keyfile;
    // Called as writing goes, with input bytes done and their total;
    // returning false stops (and removes what was written).
    std::function<bool(qint64 done, qint64 total)> progress;
};

struct PeaWriteResult
{
    QStringList volumes; // Written, in order; empty on failure.
    int objects = 0; // Files and folders stored.
    QStringList skipped; // Inputs that could not be read.
    QString error;
    bool stopped = false;

    bool ok() const { return error.isEmpty() && !stopped; }
};

// The encryption names writePea takes, PeaZip's order.
QStringList peaEncryptions();

PeaWriteResult writePea(const PeaWriteOptions &options);

// PeaZip reads a cascade (TRI, SRI, HRI) only while its key material is
// at most 128 bytes: the password, 22 bytes of header, and the keyfile's
// first 2048 bytes. Over that, PeaZip stops with a range error.
bool peaCascadeFits(qint64 passwordBytes, qint64 keyfileBytes);

} // namespace ceazip::pea
