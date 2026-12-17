// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: parser for 7-Zip's technical listing ("7z l -slt")
//
// Translated to C++/Qt 6 from PeaZip's peach.pas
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

#include "core/backends/SevenZipListParser.h"

#include "core/PathUtils.h"
#include "core/backends/SevenZipCommand.h"

#include <QSet>

#include <algorithm>

namespace ceazip::core {

namespace {

// Markers in 7-Zip's output (PeaZip: ZSTRINGS, ZSTRING, ZCHAR).
constexpr QStringView kHeaderStart(u"--");
constexpr QStringView kItemsStart(u"----------");
constexpr QLatin1Char kTrue('+');

bool isTrue(QStringView value)
{
    return value.endsWith(kTrue);
}

std::optional<quint64> parseSize(QStringView value)
{
    bool ok = false;
    const quint64 n = value.toULongLong(&ok);
    return ok ? std::optional<quint64>(n) : std::nullopt;
}

// Archive properties between the "--" and "----------" lines.
// PeaZip: the header loop of find_7zl_titles().
void parseHeader(const QList<QStringView> &lines, qsizetype begin, qsizetype end,
                 ArchiveListing &listing)
{
    for (qsizetype i = begin; i < end; ++i) {
        const QStringView line = lines.at(i);
        if (line == QLatin1StringView("WARNINGS:") || line == QLatin1StringView("ERRORS:")) {
            QStringList &target = line.startsWith(QLatin1Char('W')) ? listing.warnings
                                                                     : listing.errors;
            if (i + 1 < end && !lines.at(i + 1).isEmpty())
                target.append(lines.at(i + 1).toString());
            continue;
        }
        QStringView key;
        QStringView value;
        if (!splitSevenZipField(line, &key, &value))
            continue;
        if (key == QLatin1StringView("Type")) {
            listing.type = value.toString();
        } else if (key == QLatin1StringView("Method")) {
            if (listing.method.isEmpty())
                listing.method = value.toString();
            if (value.contains(QLatin1StringView("AES")))
                listing.encrypted = true;
        }
    }
}

// Errors printed after the item list or without any item list, such as
// "ERROR: x.7z : Cannot open encrypted archive. Wrong password?" or
// "Open ERROR: Cannot open the file as [7z] archive".
void collectTrailingErrors(const QList<QStringView> &lines, qsizetype begin,
                           ArchiveListing &listing)
{
    for (qsizetype i = begin; i < lines.size(); ++i) {
        const QStringView line = lines.at(i);
        if (line.startsWith(QLatin1StringView("ERROR: "))) {
            listing.errors.append(line.mid(7).toString());
        } else if (line.startsWith(QLatin1StringView("Open ERROR: "))) {
            // A file whose extension names a format it is not in.
            listing.errors.append(line.mid(12).toString());
        } else if (line == QLatin1StringView("ERRORS:") && i + 1 < lines.size()
                   && !lines.at(i + 1).isEmpty()) {
            listing.errors.append(lines.at(i + 1).toString());
        }
    }
}

} // namespace

QString sevenZipStreamItemName(const QString &archiveFileName)
{
    QString name = archiveFileName;
    auto chopExtension = [&name]() {
        const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
        const QString extension = dot > 0 ? name.mid(dot + 1).toLower() : QString();
        if (dot > 0)
            name.truncate(dot);
        return extension;
    };
    const QString first = chopExtension();
    // A volume number: the extension is the one before it.
    const bool volume = !first.isEmpty()
        && std::all_of(first.cbegin(), first.cend(), [](QChar c) { return c.isDigit(); });
    const QString extension = volume ? chopExtension() : first;
    if (extension == QLatin1String("tgz") || extension == QLatin1String("tbz")
        || extension == QLatin1String("tbz2") || extension == QLatin1String("txz"))
        name += QStringLiteral(".tar");
    return name;
}

bool splitSevenZipField(QStringView line, QStringView *key, QStringView *value)
{
    const qsizetype pos = line.indexOf(QLatin1StringView(" = "));
    if (pos < 0)
        return false;
    *key = line.left(pos);
    *value = line.mid(pos + 3);
    return true;
}

ArchiveListing parseSevenZipTechnicalListing(QStringView output)
{
    ArchiveListing listing;

    QList<QStringView> lines;
    for (QStringView line : output.tokenize(QLatin1Char('\n'))) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        lines.append(line);
    }

    const qsizetype headerStart = lines.indexOf(kHeaderStart);
    // Not in PeaZip: an archive comment of more than one line is printed
    // as it is, between "{" and "}", in the header, where it could pass
    // for items, errors or an encryption method. Items' comments are
    // printed on one line, so the last "}" closes it; its lines are
    // dropped.
    if (headerStart >= 0) {
        for (qsizetype i = headerStart + 1; i + 1 < lines.size(); ++i) {
            if (lines.at(i) == kItemsStart)
                break;
            if (lines.at(i) == QLatin1StringView("Comment = ") && lines.at(i + 1) == QLatin1StringView("{")) {
                // The last "}" just before a "----------": the header's end.
                qsizetype end = -1;
                for (qsizetype k = i + 2; k + 2 < lines.size(); ++k) {
                    if (lines.at(k) == QLatin1StringView("}") && lines.at(k + 1).isEmpty()
                        && lines.at(k + 2) == kItemsStart)
                        end = k;
                }
                for (qsizetype k = i + 1; k <= end; ++k)
                    lines[k] = QStringView();
                break;
            }
        }
    }
    // find_7z_titles(): the item list starts after the "----------" line.
    const qsizetype itemsStart = lines.indexOf(kItemsStart);
    if (headerStart >= 0)
        parseHeader(lines, headerStart + 1, itemsStart >= 0 ? itemsStart : lines.size(), listing);
    if (itemsStart < 0) {
        collectTrailingErrors(lines, 0, listing);
        return listing;
    }
    listing.valid = true;

    // list_slt(): records are runs of "Key = Value" lines separated by
    // lines without " = ". Some formats list the same folder more than
    // once; later duplicates are dropped (compared case-insensitively, as
    // PeaZip does).
    QSet<QString> seenFolders;
    ArchiveEntry entry;
    bool inRecord = false;

    // The archive's own path, from the header: names the item of formats
    // that keep none (bzip2, xz, and gzip without a stored name), as its
    // file name without the last extension.
    QString streamName;
    for (qsizetype h = headerStart + 1; headerStart >= 0 && h < itemsStart; ++h) {
        QStringView key;
        QStringView value;
        // The last Path: split archives name their volumes first.
        if (splitSevenZipField(lines.at(h), &key, &value) && key == QLatin1StringView("Path"))
            streamName = sevenZipStreamItemName(archiveFileName(value.toString()));
    }

    auto finishRecord = [&]() {
        if (!inRecord)
            return;
        inRecord = false;
        if (entry.path.isEmpty() && !entry.isFolder && !streamName.isEmpty()) {
            entry.path = streamName;
            entry.name = streamName;
            entry.extension = archiveFileExtension(streamName);
            streamName.clear(); // One stream only.
        }
        if (entry.name.isEmpty()) {
            entry = ArchiveEntry();
            return;
        }
        if (entry.isFolder) {
            const QString folderKey = entry.path.toLower();
            if (seenFolders.contains(folderKey)) {
                entry = ArchiveEntry();
                return;
            }
            seenFolders.insert(folderKey);
            entry.extension.clear();
            ++listing.folderCount;
        } else {
            ++listing.fileCount;
        }
        listing.totalSize += entry.size.value_or(0);
        listing.totalPackedSize += entry.packedSize.value_or(0);
        listing.entries.append(entry);
        entry = ArchiveEntry();
    };

    qsizetype i = itemsStart + 1;
    for (; i < lines.size(); ++i) {
        const QStringView line = lines.at(i);
        QStringView key;
        QStringView value;
        if (!splitSevenZipField(line, &key, &value)) {
            finishRecord();
            continue;
        }
        inRecord = true;
        if (key == QLatin1StringView("Path")) {
            entry.path = value.toString();
            entry.name = archiveFileName(entry.path);
            entry.extension = archiveFileExtension(entry.path);
        } else if (key == QLatin1StringView("Folder")) {
            if (isTrue(value))
                entry.isFolder = true;
        } else if (key == QLatin1StringView("Type")) {
            if (value == QLatin1StringView("directory"))
                entry.isFolder = true;
        } else if (key == QLatin1StringView("Attributes")) {
            entry.attributes = value.toString();
            // The Windows attribute letters come first; 'D' marks a
            // directory. Bits without a letter follow in hex ("A D0000000").
            if (entry.attributes.section(QLatin1Char(' '), 0, 0).contains(QLatin1Char('D')))
                entry.isFolder = true;
        } else if (key == QLatin1StringView("Size")) {
            entry.size = parseSize(value);
        } else if (key == QLatin1StringView("Packed Size")) {
            entry.packedSize = parseSize(value);
        } else if (key == QLatin1StringView("Modified")) {
            entry.modified = value.toString();
        } else if (key == QLatin1StringView("Created")) {
            entry.created = value.toString();
        } else if (key == QLatin1StringView("Accessed")) {
            entry.accessed = value.toString();
        } else if (key == QLatin1StringView("CRC")) {
            entry.checksum = value.toString();
        } else if (key == QLatin1StringView("SHA-1") || key == QLatin1StringView("Checksum")) {
            if (entry.checksum.isEmpty())
                entry.checksum = value.toString();
        } else if (key == QLatin1StringView("Encrypted")) {
            if (isTrue(value)) {
                entry.encrypted = true;
                listing.encrypted = true;
            }
        } else if (key == QLatin1StringView("Method")) {
            entry.method = value.toString();
            if (value.contains(QLatin1StringView("AES"))) {
                entry.encrypted = true;
                listing.encrypted = true;
            }
        } else if (key == QLatin1StringView("Comment")) {
            entry.comment = value.toString();
        }
    }
    finishRecord();

    collectTrailingErrors(lines, itemsStart + 1, listing);
    return listing;
}

ArchiveListing sevenZipListingFromRun(const QString &output, const QString &errorOutput)
{
    ArchiveListing listing = parseSevenZipTechnicalListing(output);
    // Without an item list, the error lines in standard error are all
    // there is to parse, and they are collected the same way.
    listing.errors += parseSevenZipTechnicalListing(errorOutput).errors;
    listing.needsPassword =
        !listing.valid && sevenZipOutputReportsWrongPassword(output + errorOutput);
    return listing;
}

} // namespace ceazip::core
