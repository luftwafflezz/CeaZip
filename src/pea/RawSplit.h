// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: raw file split and join (PeaZip's RFS and RFJ)
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (rfs_procedure, rfj_procedure) and rfs_utils.pas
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
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

namespace ceazip::pea {

// Called as work goes, with bytes done and their total; returning false
// stops (and removes what was written).
using RawProgress = std::function<bool(qint64 done, qint64 total)>;

// update_rfs_filename: base.001 ... base.999, base.1000...
QString rawVolumeName(const QString &base, int number);

struct SplitOptions
{
    QString input; // The file to split.
    // Volumes are output.001, output.002...; the tags go in output.check.
    // Existing files are not overwritten.
    QString output;
    qint64 volumeSize = 0; // Bytes per volume; 0 for one.
    Algorithm algorithm = Algorithm::Crc32; // None: no .check file.
    RawProgress progress;
};

struct SplitResult
{
    QStringList volumes; // Written, in order; empty on failure.
    QString checkFile; // Empty when not checked.
    QList<QByteArray> tags; // Each volume's.
    QString error;
    bool stopped = false;

    bool ok() const { return error.isEmpty() && !stopped; }
};

SplitResult splitFile(const SplitOptions &options);

struct JoinOptions
{
    QString firstVolume; // name.001; the others are found beside it.
    // The joined file; when taken, "name - 1.ext"... instead.
    QString output;
    RawProgress progress;
};

struct JoinResult
{
    QString output; // The file written.
    int volumes = 0;
    Algorithm algorithm = Algorithm::None; // From name.check, if any.
    QList<int> badVolumes; // Numbers of the volumes whose tag is wrong.
    // Numbers of volumes not found, after a gap or by name.check's count;
    // only those before the first missing one are joined.
    QList<int> missingVolumes;
    QString error;
    bool stopped = false;

    bool ok() const { return error.isEmpty() && !stopped && badVolumes.isEmpty() && missingVolumes.isEmpty(); }
};

JoinResult joinFile(const JoinOptions &options);

} // namespace ceazip::pea
