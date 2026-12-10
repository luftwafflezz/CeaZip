// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: PEA check algorithms (CRC, Adler-32 and hashes)
//
// Translated to C++/Qt 6 from PeaZip's pea_utils.pas (decode_*_control_algo) and pea.pas (init/update/finish_*_control_algo)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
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

#pragma once

#include <QByteArray>
#include <QString>

#include <memory>
#include <optional>

namespace ceazip::pea {

// Check algorithms for volumes, objects and unencrypted streams, by the
// code PEA stores (see docs/pea-format.md).
enum class Algorithm : quint8 {
    None = 0x00,
    Adler32 = 0x01,
    Crc32 = 0x02,
    Crc64 = 0x03,
    Md5 = 0x10,
    Ripemd160 = 0x11,
    Sha1 = 0x12,
    Sha256 = 0x13,
    Sha512 = 0x14,
    Whirlpool = 0x15,
    Sha3_256 = 0x16,
    Sha3_512 = 0x17,
    Blake2s = 0x18,
    Blake2b = 0x19,
};

// The algorithm a stored code stands for; nullopt for others (encryption
// codes included).
std::optional<Algorithm> algorithmFromCode(quint8 code);
// PeaZip's name: "SHA256", "CRC64", "NOALGO"...
QString algorithmName(Algorithm algorithm);
// Bytes of the stored tag (0 for None).
int tagSize(Algorithm algorithm);

// Computes a tag as PEA stores it (CRCs and Adler-32 little-endian).
class Checksum
{
public:
    explicit Checksum(Algorithm algorithm);
    ~Checksum();
    Checksum(const Checksum &) = delete;
    Checksum &operator=(const Checksum &) = delete;

    void update(const char *data, qsizetype size);
    void update(const QByteArray &data) { update(data.constData(), data.size()); }
    // The tag; the checksum is not to be used afterwards.
    QByteArray final();

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace ceazip::pea
