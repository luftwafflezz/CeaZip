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

#include "core/backends/PeaCommand.h"

#include <QFileInfo>

namespace ceazip::core {

namespace {

QString withoutPeaExtension(const QString &archive)
{
    return archive.endsWith(QStringLiteral(".pea"), Qt::CaseInsensitive) ? archive.chopped(4) : archive;
}

// PeaZip's four levels (ComboBoxPEALevel) from CeaZip's six.
QString compression(CompressionLevel level)
{
    switch (level) {
    case CompressionLevel::Store:
        return QStringLiteral("PCOMPRESS0");
    case CompressionLevel::Fastest:
    case CompressionLevel::Fast:
        return QStringLiteral("PCOMPRESS1");
    case CompressionLevel::Normal:
        return QStringLiteral("PCOMPRESS2");
    case CompressionLevel::Maximum:
    case CompressionLevel::Ultra:
        return QStringLiteral("PCOMPRESS3");
    }
    return QStringLiteral("PCOMPRESS2");
}

} // namespace

QStringList peaCreateArguments(const QString &archive, const QStringList &inputs,
                               const SevenZipAddOptions &options)
{
    QStringList arguments{QStringLiteral("PEA"), withoutPeaExtension(archive),
                          QString::number(std::max<qint64>(options.volumeSize, 0)), compression(options.level),
                          QStringLiteral("SHA3_256"), QStringLiteral("CRC32")};
    if (options.encrypt)
        arguments << (options.peaCascade ? QStringLiteral("SRIATS") : QStringLiteral("EAX256")) << QStringLiteral("STDIN")
                  << (options.keyfile.isEmpty() ? QStringLiteral("NOKEYFILE") : options.keyfile);
    else
        arguments << QStringLiteral("RIPEMD160") << QStringLiteral("BATCH");
    arguments << QStringLiteral("FROMCL") << inputs;
    return arguments;
}

QString peaFirstVolume(const QString &archive, bool split)
{
    return split ? withoutPeaExtension(archive) + QStringLiteral(".000001.pea") : archive;
}

QStringList peaSplitArguments(const QString &file, const QString &base, qint64 volumeSize,
                              const QString &check)
{
    return {QStringLiteral("RFS"), base, QString::number(volumeSize), check, QStringLiteral("BATCH"), file};
}

QStringList peaJoinArguments(const QString &firstVolume, const QString &output)
{
    return {QStringLiteral("RFJ"), firstVolume, QStringLiteral("BATCH"), output};
}

namespace {

// path, then "name - 1.ext", "name - 2.ext"... until free(candidate).
QString numberedName(const QString &path, const std::function<bool(const QString &)> &free)
{
    if (free(path))
        return path;
    const QFileInfo info(path);
    const QString folder = path.left(path.size() - info.fileName().size());
    const QString suffix = info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix();
    const QString stem = info.fileName().chopped(suffix.size());
    for (int n = 1;; ++n) {
        const QString candidate = folder + stem + QStringLiteral(" - %1").arg(n) + suffix;
        if (free(candidate))
            return candidate;
    }
}

} // namespace

QString freeSplitBase(const QString &file, qint64 count, const std::function<bool(const QString &)> &exists)
{
    return numberedName(file, [&](const QString &base) {
        if (exists(base + QStringLiteral(".check")))
            return false;
        // update_rfs_filename: .001 ... .999, then .1000...
        for (qint64 n = 1; n <= count; ++n) {
            if (exists(base + QLatin1Char('.') + QStringLiteral("%1").arg(n, 3, 10, QLatin1Char('0'))))
                return false;
        }
        return true;
    });
}

QString joinOutput(const QString &firstVolume, const std::function<bool(const QString &)> &exists)
{
    return numberedName(firstVolume.chopped(4), [&](const QString &path) { return !exists(path); });
}

QStringList peaCheckArguments(const QStringList &paths)
{
    // peach.pas's Editcommonalgo default.
    return QStringList{QStringLiteral("CHECK"),     QStringLiteral("HEX"),  QStringLiteral("CRC32"),
                       QStringLiteral("CRC64"),     QStringLiteral("MD5"),  QStringLiteral("RIPEMD160"),
                       QStringLiteral("SHA1"),      QStringLiteral("BLAKE2S"), QStringLiteral("SHA256"),
                       QStringLiteral("SHA3_256"),  QStringLiteral("ON")}
        + paths;
}

QStringList peaCompareArguments(const QString &a, const QString &b)
{
    return {QStringLiteral("COMPARE"), a, b};
}

QStringList peaWipeArguments(const QString &level, const QStringList &paths)
{
    return QStringList{QStringLiteral("WIPE"), level} + paths;
}

bool isFirstRawVolume(const QString &name)
{
    return name.size() > 4 && name.endsWith(QStringLiteral(".001"));
}

bool commandLineTooLong(const QStringList &arguments)
{
    // Linux: 128 KiB an argument; 2 MiB with the environment and the
    // pointers, of which half is left to them.
    constexpr qsizetype kEach = 128 * 1024 - 1;
    constexpr qsizetype kAll = 1024 * 1024;
    qsizetype total = 0;
    for (const QString &argument : arguments) {
        const qsizetype size = argument.toUtf8().size() + 1;
        if (size > kEach)
            return true;
        total += size + qsizetype(sizeof(char *));
    }
    return total > kAll;
}

std::optional<QByteArray> listFileContents(const QStringList &paths)
{
    QByteArray contents;
    for (const QString &path : paths) {
        if (path.contains(QLatin1Char('\n')) || path.contains(QLatin1Char('\r')))
            return std::nullopt;
        contents += path.toUtf8() + '\n';
    }
    return contents;
}

QStringList peaWithListFile(const QStringList &arguments, const QString &listFile)
{
    const QString command = arguments.value(0).toUpper();
    qsizetype inputs = -1;
    if (command == QStringLiteral("CHECK"))
        inputs = arguments.indexOf(QStringLiteral("ON")) + 1;
    else if (command == QStringLiteral("WIPE"))
        inputs = 2;
    else if (command == QStringLiteral("PEA"))
        inputs = arguments.indexOf(QStringLiteral("FROMCL"));
    if (inputs <= 0)
        return arguments;
    return arguments.mid(0, inputs) + QStringList{QStringLiteral("FROMFILE"), listFile};
}

} // namespace ceazip::core
