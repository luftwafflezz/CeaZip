// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: PeaZip's file types
//
// Translated to C++/Qt 6 from PeaZip's list_utils.pas (testext, testinput) and
// peach.pas (https://github.com/peazip/PeaZip, revision a0fcc32).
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

#include "FileTypes.h"

#include "FileTypeTable.h"

#include <QHash>

#include <algorithm>
#include <iterator>

namespace ceazip::core {

namespace {

const QHash<QString, int> &codesByExtension()
{
    static const QHash<QString, int> codes = [] {
        QHash<QString, int> result;
        for (const FileTypeEntry &entry : fileTypeTable()) {
            result.insert(QString::fromLatin1(entry.extension.data(),
                                              qsizetype(entry.extension.size())),
                          entry.code);
        }
        return result;
    }();
    return codes;
}

// The last component of a path.
QStringView fileNameOf(QStringView path)
{
    return path.sliced(path.lastIndexOf(QLatin1Char('/')) + 1);
}

// Free Pascal's ExtractFileExt: from the last dot of the file name, dot
// included; empty without a dot.
QStringView extensionOf(QStringView fileName)
{
    const qsizetype dot = fileName.lastIndexOf(QLatin1Char('.'));
    return dot < 0 ? QStringView() : fileName.sliced(dot);
}

constexpr int kSplitVolume = 10000;

} // namespace

int peazipTypeCode(const QString &path)
{
    const QStringView fileName = fileNameOf(path);
    const QString extension = extensionOf(fileName).toString().toLower();

    if (extension.isEmpty()) {
        // What 7-Zip names the data of RPM and SLP packages.
        return fileName == QStringLiteral("[Content]") ? 108 : -1;
    }
    if (extension == QStringLiteral(".00")) {
        // First volume of an old-style split RAR archive: name.rar.00.
        const QStringView rest = fileName.chopped(extension.size());
        return extensionOf(rest).compare(QStringLiteral(".rar"), Qt::CaseInsensitive) == 0 ? 13 : -1;
    }
    const auto found = codesByExtension().constFind(extension);
    if (found != codesByExtension().cend())
        return found.value();
    // First volume written by split: name.aa, or name.xaa.
    if (extension.size() > 2 && extension.endsWith(QStringLiteral("aa")))
        return kSplitVolume;
    return -1;
}

FileTypeGroup fileTypeGroup(int code)
{
    if (code < 0)
        return FileTypeGroup::Unknown;
    if (code < 100)
        return FileTypeGroup::Archive;
    if (code < 200)
        return FileTypeGroup::Package;
    if (code < 500)
        return FileTypeGroup::DiskImage;
    if (code < 1000)
        return FileTypeGroup::NotUsuallyArchive;
    if (code < kSplitVolume)
        return FileTypeGroup::OtherBackend;
    if (code == kSplitVolume)
        return FileTypeGroup::SplitVolume;
    return FileTypeGroup::Pea;
}

Backend backendFor(const QString &path)
{
    switch (const int code = peazipTypeCode(path)) {
    case 2000:
        return Backend::Zpaq;
    case 2001:
    case 2002:
    case 2003:
    case 2004:
        return Backend::Paq;
    case 2501:
    case 2505:
    case 2508:
        return Backend::Lpaq;
    case 1001:
    case 1002:
    case 1003:
        return Backend::Quad;
    case 3001:
        return Backend::Ace;
    case 4001:
    case 4002:
        return Backend::FreeArc;
    case 5001:
        return Backend::Brotli;
    case 5002:
        return Backend::Zstd;
    case 10001:
        return Backend::Pea;
    default:
        return code >= 0 ? Backend::SevenZip : Backend::None;
    }
}

bool opensAsArchive(const QString &path, bool browsePackages)
{
    const int code = peazipTypeCode(path);
    if (code < 0 || (code >= 501 && code <= 503))
        return false;
    if (code >= 100 && code < 500)
        return browsePackages;
    return true;
}

bool canBrowse(const QString &path, bool browsePackages)
{
    const Backend backend = backendFor(path);
    return opensAsArchive(path, browsePackages)
        && (backend == Backend::SevenZip || backend == Backend::Zstd || backend == Backend::Brotli
            || backend == Backend::Zpaq || backend == Backend::Ace || backend == Backend::Pea);
}

QStringList archiveNameFilters()
{
    QStringList filters;
    for (const FileTypeEntry &entry : fileTypeTable()) {
        // The types of other programs CeaZip opens too: zpaq, ACE, brotli,
        // zstd, and its own PEA.
        static constexpr int kOthers[] = {2000, 3001, 5001, 5002, 10001};
        const bool other = std::find(std::begin(kOthers), std::end(kOthers), entry.code) != std::end(kOthers);
        if ((entry.code >= 0 && entry.code <= 500) || entry.code == kSplitVolume || other) {
            filters << QLatin1String("*")
                           + QLatin1String(entry.extension.data(), qsizetype(entry.extension.size()));
        }
    }
    filters << QStringLiteral("*.rar.00");
    return filters;
}

} // namespace ceazip::core
