// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: ACE listings, and command lines for unace
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (compose_unace_cl,
// browse_ace) (https://github.com/peazip/PeaZip, revision a0fcc32).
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

#include "AceCommand.h"

#include "core/PathUtils.h"

#include <QCoreApplication>
#include <QFile>
#include <QtEndian>

#include <array>

namespace ceazip::core {

namespace {

// ACE 2.0 header blocks: a 16-bit CRC and size, then that many bytes
// starting with the type and the flags.
enum BlockType : quint8 {
    MainBlock = 0,
    File32Block = 1,
    File64Block = 3,
};
enum BlockFlag : quint16 {
    AddSize = 0x0001,     // Data follows the block (its size is in the block).
    Wide = 0x0004,        // A file's sizes are 64-bit.
    MultiVolume = 0x0800, // Main header: one of several volumes.
    FromPrevious = 0x1000, // A file continued from the previous volume.
    ToNext = 0x2000,      // A file continued in the next volume.
    Password = 0x4000,    // A file's data is encrypted.
};
constexpr quint16 kDirectoryAttribute = 0x10;

QString tr(const char *text)
{
    return QCoreApplication::translate("ceazip::core::AceListing", text);
}

// ACE's CRC: CRC-32 without the final inversion.
quint32 aceCrc(const char *data, qsizetype size)
{
    static const std::array<quint32, 256> table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 value = i;
            for (int bit = 0; bit < 8; ++bit)
                value = (value >> 1) ^ (0xEDB88320u & (0u - (value & 1u)));
            t[i] = value;
        }
        return t;
    }();
    quint32 value = 0xFFFFFFFFu;
    for (qsizetype i = 0; i < size; ++i)
        value = (value >> 8) ^ table[(value ^ quint8(data[i])) & 0xFFu];
    return value;
}

QString dosTime(quint32 time)
{
    return QStringLiteral("%1-%2-%3 %4:%5:%6")
        .arg((time >> 25) + 1980)
        .arg((time >> 21) & 0x0F, 2, 10, QLatin1Char('0'))
        .arg((time >> 16) & 0x1F, 2, 10, QLatin1Char('0'))
        .arg((time >> 11) & 0x1F, 2, 10, QLatin1Char('0'))
        .arg((time >> 5) & 0x3F, 2, 10, QLatin1Char('0'))
        .arg((time & 0x1F) * 2, 2, 10, QLatin1Char('0'));
}

QString methodName(quint8 type)
{
    switch (type) {
    case 0:
        return QStringLiteral("stored");
    case 1:
        return QStringLiteral("LZ77");
    case 2:
        return QStringLiteral("blocked");
    default:
        return QString::number(type);
    }
}

// Reads little-endian fields from a block, noting when it runs short.
class Reader
{
public:
    explicit Reader(const QByteArray &bytes)
        : m_bytes(bytes)
    {
    }
    bool ok() const { return m_ok; }
    quint8 u8() { return quint8(take(1)); }
    quint16 u16() { return quint16(take(2)); }
    quint32 u32() { return quint32(take(4)); }
    quint64 u64() { return take(8); }
    QByteArray bytes(qsizetype size)
    {
        if (size > m_bytes.size() - m_pos) {
            m_ok = false;
            return {};
        }
        const QByteArray out = m_bytes.mid(m_pos, size);
        m_pos += size;
        return out;
    }

private:
    quint64 take(int size)
    {
        if (size > m_bytes.size() - m_pos) {
            m_ok = false;
            return 0;
        }
        quint64 value = 0;
        for (int i = size - 1; i >= 0; --i)
            value = (value << 8) | quint8(m_bytes.at(m_pos + i));
        m_pos += size;
        return value;
    }

    const QByteArray &m_bytes;
    qsizetype m_pos = 0;
    bool m_ok = true;
};

} // namespace

QStringList aceTestArguments(const QString &archive)
{
    // -y: unace asks before overwriting, and nobody can answer.
    return {QStringLiteral("t"), QStringLiteral("-y"), archive};
}

QStringList aceExtractArguments(const QString &archive, const QString &outputDirectory)
{
    // compose_unace_cl sets the output as unace's working folder (for a
    // Windows build failing on spaces); unace takes it as <base_dir>/.
    return {QStringLiteral("x"), QStringLiteral("-y"), archive,
            outputDirectory + QLatin1Char('/')};
}

ArchiveListing readAceListing(const QString &archive)
{
    ArchiveListing listing;
    listing.type = QStringLiteral("ace");
    QFile file(archive);
    if (!file.open(QIODevice::ReadOnly)) {
        listing.errors << file.errorString();
        return listing;
    }
    bool sawMain = false;
    while (!file.atEnd()) {
        const QByteArray head = file.read(4);
        if (head.size() < 4) {
            listing.errors << tr("The archive ends in the middle of a header.");
            return listing;
        }
        const quint16 crc = qFromLittleEndian<quint16>(head.constData());
        const quint16 size = qFromLittleEndian<quint16>(head.constData() + 2);
        const QByteArray body = file.read(size);
        if (body.size() < size || size < 3) {
            listing.errors << tr("The archive ends in the middle of a header.");
            return listing;
        }
        if ((aceCrc(body.constData(), body.size()) & 0xFFFFu) != crc) {
            listing.errors << (sawMain ? tr("A header is damaged.")
                                       : tr("This is not an ACE archive."));
            return listing;
        }
        Reader reader(body);
        const quint8 type = reader.u8();
        const quint16 flags = reader.u16();
        if (!sawMain) {
            if (type != MainBlock || reader.bytes(7) != "**ACE**") {
                listing.errors << tr("This is not an ACE archive.");
                return listing;
            }
            // unace goes on to the next volume (.c00...) by itself, and
            // CeaZip has not read it.
            if (flags & MultiVolume) {
                listing.errors << tr("Archives split into volumes cannot be opened yet.");
                return listing;
            }
            sawMain = true;
            continue;
        }
        quint64 dataSize = 0;
        if (type == File32Block || type == File64Block) {
            // Read as unace reads it, or refused: a header it reads
            // otherwise could hide names from the checks.
            const bool wide = flags & Wide;
            if (wide != (type == File64Block)) {
                listing.errors << tr("A header is damaged.");
                return listing;
            }
            if (flags & (FromPrevious | ToNext)) {
                listing.errors << tr("Archives split into volumes cannot be opened yet.");
                return listing;
            }
            const quint64 packed = wide ? reader.u64() : reader.u32();
            const quint64 original = wide ? reader.u64() : reader.u32();
            const quint32 time = reader.u32();
            const quint32 attributes = reader.u32();
            reader.u32(); // CRC of the contents.
            const quint8 method = reader.u8();
            reader.u8();  // Quality.
            reader.u16(); // Parameters.
            reader.u16(); // Reserved.
            const QByteArray name = reader.bytes(reader.u16());
            if (!reader.ok()) {
                listing.errors << tr("A header is damaged.");
                return listing;
            }
            // unace skips the data only when ADDSIZE says it follows.
            if (!(flags & AddSize) && packed != 0) {
                listing.errors << tr("A header is damaged.");
                return listing;
            }
            dataSize = packed;
            ArchiveEntry entry;
            entry.path = QString::fromLocal8Bit(name).replace(QLatin1Char('\\'), QLatin1Char('/'));
            entry.name = entry.path.mid(entry.path.lastIndexOf(QLatin1Char('/')) + 1);
            entry.isFolder = attributes & kDirectoryAttribute;
            entry.modified = dosTime(time);
            entry.method = methodName(method);
            entry.encrypted = flags & Password;
            listing.encrypted = listing.encrypted || entry.encrypted;
            if (entry.isFolder) {
                ++listing.folderCount;
            } else {
                entry.extension = archiveFileExtension(entry.name);
                entry.size = original;
                entry.packedSize = packed;
                listing.totalSize += original;
                listing.totalPackedSize += packed;
                ++listing.fileCount;
            }
            listing.entries << entry;
        } else if (flags & AddSize) {
            // Recovery records and blocks of later versions: skipped.
            dataSize = type >= 4 ? reader.u64() : reader.u32();
            if (!reader.ok()) {
                listing.errors << tr("A header is damaged.");
                return listing;
            }
        }
        if (dataSize > quint64(file.size() - file.pos())) {
            listing.errors << tr("The archive ends in the middle of a file.");
            return listing;
        }
        file.seek(file.pos() + qint64(dataSize));
    }
    if (!sawMain)
        listing.errors << tr("This is not an ACE archive.");
    listing.valid = listing.errors.isEmpty();
    return listing;
}

QStringList unsafeAcePaths(const QList<ArchiveEntry> &entries)
{
    QStringList unsafe;
    for (const ArchiveEntry &entry : entries) {
        // "C:name": unace writes it beside the archive.
        if (entry.path.startsWith(QLatin1Char('/'))
            || (entry.path.size() > 1 && entry.path.at(1) == QLatin1Char(':'))
            || entry.path.split(QLatin1Char('/')).contains(QLatin1String("..")))
            unsafe << entry.path;
    }
    return unsafe;
}

} // namespace ceazip::core
