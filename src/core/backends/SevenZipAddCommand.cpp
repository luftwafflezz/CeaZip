// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines for creating archives with 7-Zip
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (compose_archive_cl,
// setarchivecomplevel, get_new_archive_name, getarch_baseoutname)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-09. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "SevenZipAddCommand.h"

#include <QDir>
#include <QFileInfo>

namespace ceazip::core {

namespace {

QString typeSwitch(ArchiveType type)
{
    switch (type) {
    case ArchiveType::SevenZip:
        return QStringLiteral("-t7z");
    case ArchiveType::Zip:
        return QStringLiteral("-tzip");
    case ArchiveType::Tar:
        return QStringLiteral("-ttar");
    case ArchiveType::Gzip:
        return QStringLiteral("-tgzip");
    case ArchiveType::Bzip2:
        return QStringLiteral("-tbzip2");
    case ArchiveType::Xz:
        return QStringLiteral("-txz");
    case ArchiveType::Wim:
        return QStringLiteral("-twim");
    case ArchiveType::Zstd:
    case ArchiveType::Brotli:
    case ArchiveType::Zpaq:
    case ArchiveType::Upx:
    case ArchiveType::Pea:
        break;
    }
    return QString();
}

// setarchivecomplevel()'s default branch, for 7-Zip's own methods.
QString levelSwitch(CompressionLevel level)
{
    switch (level) {
    case CompressionLevel::Store:
        return QStringLiteral("-mx0");
    case CompressionLevel::Fastest:
        return QStringLiteral("-mx1");
    case CompressionLevel::Fast:
        return QStringLiteral("-mx3");
    case CompressionLevel::Normal:
        return QStringLiteral("-mx5");
    case CompressionLevel::Maximum:
        return QStringLiteral("-mx7");
    case CompressionLevel::Ultra:
        return QStringLiteral("-mx9");
    }
    return QString();
}

bool takesLevel(ArchiveType type)
{
    return type != ArchiveType::Tar && type != ArchiveType::Wim;
}

} // namespace

QByteArray sevenZipAddPasswordInput(const QString &password)
{
    const QByteArray line = password.toUtf8() + '\n';
    return line + line;
}

QString withoutArchiveExtension(const QString &name, ArchiveType type)
{
    const QString extension = archiveExtension(type);
    if (name.size() > extension.size() && name.endsWith(extension, Qt::CaseInsensitive))
        return name.left(name.size() - extension.size());
    return name;
}

QStringList sevenZipMethods(ArchiveType type)
{
    switch (type) {
    case ArchiveType::SevenZip:
        return {QStringLiteral("LZMA2"), QStringLiteral("LZMA"), QStringLiteral("PPMd"),
                QStringLiteral("BZip2"), QStringLiteral("Deflate")};
    case ArchiveType::Zip:
        return {QStringLiteral("Deflate"), QStringLiteral("Deflate64"), QStringLiteral("BZip2"),
                QStringLiteral("LZMA"), QStringLiteral("PPMd")};
    default:
        return {};
    }
}

bool canEncrypt(ArchiveType type)
{
    return type == ArchiveType::SevenZip || type == ArchiveType::Zip || type == ArchiveType::Pea;
}

bool takesSingleFile(ArchiveType type)
{
    return type == ArchiveType::Gzip || type == ArchiveType::Bzip2 || type == ArchiveType::Xz
        || type == ArchiveType::Zstd || type == ArchiveType::Brotli || type == ArchiveType::Upx;
}

bool canTarBefore(ArchiveType type)
{
    return type != ArchiveType::Tar && type != ArchiveType::Upx;
}

bool sevenZipWrites(ArchiveType type)
{
    return type != ArchiveType::Zstd && type != ArchiveType::Brotli && type != ArchiveType::Zpaq
        && type != ArchiveType::Upx && type != ArchiveType::Pea;
}

bool writesVolumes(ArchiveType type)
{
    return sevenZipWrites(type) || type == ArchiveType::Pea;
}

QString archiveExtension(ArchiveType type)
{
    switch (type) {
    case ArchiveType::SevenZip:
        return QStringLiteral(".7z");
    case ArchiveType::Zip:
        return QStringLiteral(".zip");
    case ArchiveType::Tar:
        return QStringLiteral(".tar");
    case ArchiveType::Gzip:
        return QStringLiteral(".gz");
    case ArchiveType::Bzip2:
        return QStringLiteral(".bz2");
    case ArchiveType::Xz:
        return QStringLiteral(".xz");
    case ArchiveType::Wim:
        return QStringLiteral(".wim");
    case ArchiveType::Zstd:
        return QStringLiteral(".zst");
    case ArchiveType::Brotli:
        return QStringLiteral(".br");
    case ArchiveType::Zpaq:
        return QStringLiteral(".zpaq");
    case ArchiveType::Upx:
        return QString();
    case ArchiveType::Pea:
        return QStringLiteral(".pea");
    }
    return QString();
}

QString archiveExtension(const SevenZipAddOptions &options)
{
    const QString extension = archiveExtension(options.type);
    return options.tarBefore ? archiveExtension(ArchiveType::Tar) + extension : extension;
}

QStringList sevenZipAddArguments(const QString &archive, const QStringList &inputs,
                                 const SevenZipAddOptions &options)
{
    const ArchiveType type = options.type;
    QStringList args{QStringLiteral("a"), typeSwitch(type)};

    // Compressor: -m0= for 7z, -mm= for zip; Copy when storing. gzip,
    // bzip2 and xz have a single compressor.
    const QStringList methods = sevenZipMethods(type);
    if (!methods.isEmpty()) {
        QString method = methods.contains(options.method) ? options.method : methods.first();
        if (options.level == CompressionLevel::Store)
            method = QStringLiteral("Copy");
        args << (type == ArchiveType::SevenZip ? QStringLiteral("-m0=") : QStringLiteral("-mm="))
                    + method;
    }
    if (takesLevel(type))
        args << levelSwitch(options.level);
    if (type == ArchiveType::SevenZip && !options.solid)
        args << QStringLiteral("-ms=off");

    // The password itself is read from standard input (PeaZip's pipe mode).
    if (options.encrypt && canEncrypt(type)) {
        args << QStringLiteral("-p");
        if (type == ArchiveType::SevenZip && options.encryptNames)
            args << QStringLiteral("-mhe=on");
        // AES-256 is 7z's own; zip needs asking, else it uses ZipCrypto.
        if (type == ArchiveType::Zip && options.zipAes)
            args << QStringLiteral("-mem=AES256");
    }
    args << QStringLiteral("-bb1") << QStringLiteral("-bse1") << QStringLiteral("-bsp2");
    if (options.volumeSize > 0)
        args << QStringLiteral("-v") + QString::number(options.volumeSize);
    // Links are stored as links, not followed (PeaZip's default, snl7z):
    // a link to ".." or to a private folder must not pull it in. Not in
    // gzip, bzip2 or xz, which hold one file and no link: they would hold
    // the link's text instead of the file.
    if (type != ArchiveType::Gzip && type != ArchiveType::Bzip2 && type != ArchiveType::Xz)
        args << QStringLiteral("-snl");
    // Not in PeaZip: the inputs are real names, not patterns; with
    // exclusions, which -spd would turn off, inputs are checked for
    // wildcards instead (see hasWildcards()).
    const QStringList excludes = sevenZipFilterSwitches(options.filters, false);
    args << excludes;
    if (excludes.isEmpty())
        args << QStringLiteral("-spd");
    args << QStringLiteral("--") << archive << inputs;
    return args;
}

QString baseArchiveName(const QStringList &inputs, bool singleFileType,
                        const std::function<bool(const QString &)> &isFolder)
{
    if (inputs.size() == 1) {
        QString path = inputs.first();
        const bool folder = isFolder(path);
        while (path.size() > 1 && path.endsWith(QLatin1Char('/')))
            path.chop(1);
        const QFileInfo info(path);
        QString name = info.fileName();
        if (!folder && !singleFileType) {
            // Without its last extension; a name that is only an extension
            // (".bashrc") stays whole.
            const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
            if (dot > 0)
                name.truncate(dot);
        }
        if (!name.isEmpty())
            return name;
    } else if (!inputs.isEmpty()) {
        const QString folder = QFileInfo(inputs.first()).dir().dirName();
        if (!folder.isEmpty() && folder != QLatin1String("."))
            return folder;
    }
    return QStringLiteral("archive");
}

QString uniqueArchivePath(const QString &path, bool split,
                          const std::function<bool(const QString &)> &exists)
{
    auto taken = [&](const QString &candidate) {
        // PEA volumes are name.000001.pea, 7-Zip's name.ext.001.
        const bool pea = candidate.endsWith(QStringLiteral(".pea"), Qt::CaseInsensitive);
        return exists(candidate)
            || (split && exists(pea ? candidate.chopped(4) + QStringLiteral(".000001.pea")
                                    : candidate + QStringLiteral(".001")));
    };
    if (!taken(path))
        return path;
    // get_new_archive_name(): the number goes before the extension, and
    // before ".tar" of ".tar.<ext>".
    const QFileInfo info(path);
    const QString folder = info.path();
    QString stem = info.fileName();
    QString extension;
    const qsizetype dot = stem.lastIndexOf(QLatin1Char('.'));
    if (dot > 0) {
        extension = stem.mid(dot);
        stem.truncate(dot);
        if (stem.endsWith(QStringLiteral(".tar"))) {
            stem.chop(4);
            extension.prepend(QStringLiteral(".tar"));
        }
    }
    for (int i = 1;; ++i) {
        const QString candidate =
            folder + QLatin1Char('/') + stem + QStringLiteral(" - ") + QString::number(i) + extension;
        if (!taken(candidate))
            return candidate;
    }
}

QList<VolumePreset> volumePresets()
{
    constexpr qint64 MB = 1024 * 1024;
    // PeaZip's split presets (compose_archive_cl).
    return {
        {QStringLiteral("Floppy 1.44 MB"), 1457664},
        {QStringLiteral("Mail 10 MB"), 10 * MB},
        {QStringLiteral("Mail 25 MB"), 25 * MB},
        {QStringLiteral("CD 650 MB"), 650 * MB},
        {QStringLiteral("CD 700 MB"), 700 * MB},
        {QStringLiteral("FAT32 4092 MB"), 4092 * MB},
        {QStringLiteral("DVD 4.7 GB"), 4480 * MB},
        {QStringLiteral("DVD DL 8.5 GB"), 8128 * MB},
        {QStringLiteral("Blu-ray 25 GB"), 23040 * MB},
        {QStringLiteral("Blu-ray DL 50 GB"), 23040 * MB * 2},
        {QStringLiteral("BDXL 100 GB"), 23040 * MB * 4},
        {QStringLiteral("BDXL 128 GB"), 23040 * MB * 5},
    };
}

} // namespace ceazip::core
