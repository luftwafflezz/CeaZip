// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: writes minimal PEA archives for tests (no checks, no compression),
// for names PeaZip's own pea cannot be made to store
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QByteArray>
#include <QList>
#include <QtEndian>

namespace testsupport {

struct PeaItem
{
    QByteArray name; // Stored as is; folders end with a separator.
    QByteArray data;
    bool folder = false;
};

inline QByteArray peaArchive(const QList<PeaItem> &items)
{
    auto le = [](auto value) {
        QByteArray bytes(sizeof(value), '\0');
        qToLittleEndian(value, bytes.data());
        return bytes;
    };
    QByteArray out = QByteArray::fromHex("ea010600000030012100"); // NOALGO volumes
    out += QByteArray::fromHex("0000504f440000000000"); // no compression, NOALGO
    for (const PeaItem &item : items) {
        out += le(quint16(item.name.size())) + item.name;
        out += le(quint32(1700000000)) + le(quint32(item.folder ? 0x30 : 0x20));
        if (!item.folder)
            out += le(quint64(item.data.size())) + item.data;
    }
    out += le(quint16(0)) + QByteArrayLiteral("EOA") + '\0';
    return out;
}

} // namespace testsupport
