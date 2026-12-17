// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines for ceazip-pea creating PEA archives
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (the PEA branch of compose_archive_cl)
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

#include "core/backends/SevenZipAddCommand.h"

#include <QString>
#include <QByteArray>
#include <QStringList>

#include <optional>

#include <functional>

namespace ceazip::core {

// ceazip-pea's arguments creating archive (ending ".pea") from inputs, with
// PeaZip's default checks: SHA3-256 volumes, CRC32 objects, a RIPEMD-160
// stream, or SRIATS encryption with the password on standard input.
QStringList peaCreateArguments(const QString &archive, const QStringList &inputs,
                               const SevenZipAddOptions &options);

// The first file written for archive ("name.pea"): itself, or
// "name.000001.pea" when split.
QString peaFirstVolume(const QString &archive, bool split);

// ceazip-pea's arguments splitting file into base.001, base.002... of
// volumeSize bytes, with check (PeaZip's name, "NOALGO" for none) tags in
// base.check (pea's RFS).
QStringList peaSplitArguments(const QString &file, const QString &base, qint64 volumeSize,
                              const QString &check);

// Joining firstVolume (name.001) and those after it into output (pea's RFJ).
QStringList peaJoinArguments(const QString &firstVolume, const QString &output);

// The base for splitting file into count volumes: file itself, or
// "name - 1.ext"... where none of base.001... and base.check exists.
QString freeSplitBase(const QString &file, qint64 count, const std::function<bool(const QString &)> &exists);

// Where joining firstVolume goes: its name without ".001", or
// "name - 1.ext"... if that exists.
QString joinOutput(const QString &firstVolume, const std::function<bool(const QString &)> &exists);

// ceazip-pea's arguments hashing files and folders with PeaZip's common
// algorithms (pea's CHECK, shown as hexadecimal).
QStringList peaCheckArguments(const QStringList &paths);

// Comparing two files byte by byte (pea's COMPARE).
QStringList peaCompareArguments(const QString &a, const QString &b);

// Deleting paths at level (pea's WIPE: "QUICK", "RECYCLE", "ZERO",
// "VERY_FAST"... "VERY_SLOW").
QStringList peaWipeArguments(const QString &level, const QStringList &paths);

// Whether name is the first of raw split volumes (name.001).
bool isFirstRawVolume(const QString &name);

// A command line with paths too many for Linux (2 MiB in all, 128 KiB
// each): its paths go in a list file instead.
bool commandLineTooLong(const QStringList &arguments);
// Paths as a list file holds them (UTF-8, one a line); none for a name
// with a line break.
std::optional<QByteArray> listFileContents(const QStringList &paths);
// CHECK, WIPE or PEA arguments with their inputs read from listFile.
QStringList peaWithListFile(const QStringList &arguments, const QString &listFile);

} // namespace ceazip::core
