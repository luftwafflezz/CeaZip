// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: checksum reports
//
// Translated to C++/Qt 6 from PeaZip's unitreport.pas (save_report, save_hashfn)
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

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace ceazip::core {

// What save_report writes: txt and tsv separated by tabs, csv by a comma
// or a semicolon.
enum class ReportFormat { Txt, Tsv, CsvComma, CsvSemicolon };

struct ChecksumRow
{
    QString path;
    qint64 size = 0;
    QHash<QString, QString> hashes; // By algorithm name.
};

// The checksums ceazip-pea CHECK printed, as FormReport's table.
struct ChecksumReport
{
    QStringList algorithms; // In the order printed.
    QList<ChecksumRow> rows;
    QStringList notes; // Errors and the summary, in order.

    // A header row, a row per file, then the notes.
    QString text(ReportFormat format) const;
    // "hash  name" lines for algorithm (sha256sum's form), names relative
    // to folder; empty when no file has that algorithm.
    QString hashList(const QString &algorithm, const QString &folder) const;
};

ChecksumReport parseChecksumOutput(const QString &output);

// The format to save a report named path in: its extension's (.txt, .tsv,
// .csv), else chosen's; a .csv keeps a chosen csv separator.
ReportFormat reportFormatFor(const QString &path, ReportFormat chosen);

} // namespace ceazip::core
