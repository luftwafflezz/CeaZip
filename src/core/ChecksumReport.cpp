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

#include "core/ChecksumReport.h"

#include <QDir>
#include <QRegularExpression>

namespace ceazip::core {

namespace {

QString field(const QString &value, ReportFormat format)
{
    const QChar separator = format == ReportFormat::CsvComma       ? QLatin1Char(',')
                            : format == ReportFormat::CsvSemicolon ? QLatin1Char(';')
                                                                   : QLatin1Char('\t');
    if (format == ReportFormat::CsvComma || format == ReportFormat::CsvSemicolon) {
        if (value.contains(separator) || value.contains(QLatin1Char('"')) || value.contains(QLatin1Char('\n')))
            return QLatin1Char('"') + QString(value).replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
        return value;
    }
    // Tabs and line breaks in names would break the columns.
    return QString(value).replace(QLatin1Char('\t'), QLatin1Char(' ')).replace(QLatin1Char('\n'), QLatin1Char(' '));
}

} // namespace

QString ChecksumReport::text(ReportFormat format) const
{
    const QString separator = format == ReportFormat::CsvComma       ? QStringLiteral(",")
                              : format == ReportFormat::CsvSemicolon ? QStringLiteral(";")
                                                                     : QStringLiteral("\t");
    QStringList lines;
    QStringList header{QStringLiteral("File"), QStringLiteral("Size")};
    header << algorithms;
    for (QString &name : header)
        name = field(name, format);
    lines << header.join(separator);
    for (const ChecksumRow &row : rows) {
        QStringList cells{field(row.path, format), QString::number(row.size)};
        for (const QString &algorithm : algorithms)
            cells << field(row.hashes.value(algorithm), format);
        lines << cells.join(separator);
    }
    lines << notes;
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString ChecksumReport::hashList(const QString &algorithm, const QString &folder) const
{
    QString list;
    const QDir base(folder);
    for (const ChecksumRow &row : rows) {
        const QString hash = row.hashes.value(algorithm);
        if (hash.isEmpty())
            continue;
        // CRCs with the size, as save_hashfn (and pea's CRC32SAVE) write
        // them; the others as sha256sum and the like.
        if (algorithm.startsWith(QLatin1String("CRC")))
            list += hash + QLatin1Char(' ') + QString::number(row.size) + QLatin1Char(' ');
        else
            list += hash + QStringLiteral("  ");
        list += base.relativeFilePath(row.path) + QLatin1Char('\n');
    }
    return list;
}

ReportFormat reportFormatFor(const QString &path, ReportFormat chosen)
{
    const QString name = path.section(QLatin1Char('/'), -1).toLower();
    if (name.endsWith(QLatin1String(".txt")))
        return ReportFormat::Txt;
    if (name.endsWith(QLatin1String(".tsv")))
        return ReportFormat::Tsv;
    if (name.endsWith(QLatin1String(".csv")))
        return chosen == ReportFormat::CsvSemicolon ? ReportFormat::CsvSemicolon : ReportFormat::CsvComma;
    return chosen;
}

ChecksumReport parseChecksumOutput(const QString &output)
{
    static const QRegularExpression file(QStringLiteral("^(.+) \\((\\d+) bytes\\)$"));
    static const QRegularExpression hash(QStringLiteral("^  ([A-Za-z0-9_]+): (\\S+)$"));
    ChecksumReport report;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        if (const QRegularExpressionMatch m = hash.match(line); m.hasMatch() && !report.rows.isEmpty()) {
            const QString name = m.captured(1);
            if (!report.algorithms.contains(name))
                report.algorithms << name;
            report.rows.last().hashes.insert(name, m.captured(2));
        } else if (const QRegularExpressionMatch f = file.match(line); f.hasMatch()) {
            report.rows.append({f.captured(1), f.captured(2).toLongLong(), {}});
        } else if (!line.trimmed().isEmpty()) {
            report.notes << line.trimmed();
        }
    }
    return report;
}

} // namespace ceazip::core
