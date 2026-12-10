// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: writes small stored (uncompressed) ACE 2.0 archives for tests.
// No free program creates ACE archives on Linux.
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QByteArray>
#include <QList>
#include <QtEndian>

namespace testsupport {

struct AceItem
{
    QByteArray name;   // As stored, "\" between folders.
    QByteArray data;   // Contents of a file.
    bool folder = false;
    // 0x0001 ADDSIZE (the data follows), 0x0004 64-bit sizes, 0x1000 and
    // 0x2000 continued from or in another volume, 0x4000 a password.
    quint16 flags = 0x0001;
};

class AceWriter
{
public:
    // ACE's CRC: CRC-32 without the final inversion.
    static quint32 crc(const QByteArray &data)
    {
        quint32 value = 0xFFFFFFFFu;
        for (const char byte : data) {
            value ^= quint8(byte);
            for (int bit = 0; bit < 8; ++bit)
                value = (value >> 1) ^ (0xEDB88320u & (0u - (value & 1u)));
        }
        return value;
    }

    // 2026-12-10 12:30:00 as a DOS date and time.
    static constexpr quint32 kTime = (2026u - 1980u) << 25 | 12u << 21 | 10u << 16 | 12u << 11
        | 30u << 5;

    static QByteArray block(const QByteArray &body)
    {
        QByteArray out;
        append16(out, quint16(crc(body) & 0xFFFFu));
        append16(out, quint16(body.size()));
        return out + body;
    }

    static QByteArray mainHeader(quint16 flags = 0)
    {
        QByteArray body;
        body.append(char(0));       // Type: main.
        append16(body, flags);      // 0x0800: one of several volumes.
        body.append("**ACE**", 7);
        body.append(char(20));      // Version to extract.
        body.append(char(20));      // Version created.
        body.append(char(3));       // Host: Unix.
        body.append(char(0));       // Volume.
        append32(body, kTime);
        body.append(QByteArray(8, '\0'));
        return block(body);
    }

    static QByteArray fileHeader(const AceItem &item)
    {
        QByteArray body;
        body.append(char(1)); // Type: file.
        append16(body, item.flags);
        append32(body, quint32(item.data.size())); // Packed.
        append32(body, quint32(item.data.size())); // Original.
        append32(body, kTime);
        append32(body, item.folder ? 0x10u : 0x20u); // Attributes.
        append32(body, crc(item.data));
        body.append(char(0)); // Stored.
        body.append(char(0)); // Quality.
        append16(body, 0);    // Parameters.
        append16(body, 0);    // Reserved.
        append16(body, quint16(item.name.size()));
        body.append(item.name);
        return block(body) + item.data;
    }

    static QByteArray archive(const QList<AceItem> &items, quint16 mainFlags = 0)
    {
        QByteArray out = mainHeader(mainFlags);
        for (const AceItem &item : items)
            out += fileHeader(item);
        return out;
    }

private:
    static void append16(QByteArray &out, quint16 value)
    {
        char bytes[2];
        qToLittleEndian(value, bytes);
        out.append(bytes, 2);
    }
    static void append32(QByteArray &out, quint32 value)
    {
        char bytes[4];
        qToLittleEndian(value, bytes);
        out.append(bytes, 4);
    }
};

} // namespace testsupport
