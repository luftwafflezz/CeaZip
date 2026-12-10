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

#include "pea/Checksum.h"

#include <QtEndian>

#include <botan/hash.h>
#include <zlib.h>

#include <array>

namespace ceazip::pea {

namespace {

struct AlgorithmInfo
{
    Algorithm algorithm;
    const char *name; // PeaZip's
    int tagSize;
    const char *botan; // Botan's name, for the hashes
};

constexpr std::array kAlgorithms{
    AlgorithmInfo{Algorithm::None, "NOALGO", 0, nullptr},
    AlgorithmInfo{Algorithm::Adler32, "ADLER32", 4, nullptr},
    AlgorithmInfo{Algorithm::Crc32, "CRC32", 4, nullptr},
    AlgorithmInfo{Algorithm::Crc64, "CRC64", 8, nullptr},
    AlgorithmInfo{Algorithm::Md5, "MD5", 16, "MD5"},
    AlgorithmInfo{Algorithm::Ripemd160, "RIPEMD160", 20, "RIPEMD-160"},
    AlgorithmInfo{Algorithm::Sha1, "SHA1", 20, "SHA-1"},
    AlgorithmInfo{Algorithm::Sha256, "SHA256", 32, "SHA-256"},
    AlgorithmInfo{Algorithm::Sha512, "SHA512", 64, "SHA-512"},
    AlgorithmInfo{Algorithm::Whirlpool, "WHIRLPOOL", 64, "Whirlpool"},
    AlgorithmInfo{Algorithm::Sha3_256, "SHA3_256", 32, "SHA-3(256)"},
    AlgorithmInfo{Algorithm::Sha3_512, "SHA3_512", 64, "SHA-3(512)"},
    AlgorithmInfo{Algorithm::Blake2s, "BLAKE2S", 32, "BLAKE2s(256)"},
    AlgorithmInfo{Algorithm::Blake2b, "BLAKE2B", 64, "BLAKE2b(512)"},
};

const AlgorithmInfo &info(Algorithm algorithm)
{
    for (const AlgorithmInfo &entry : kAlgorithms) {
        if (entry.algorithm == algorithm)
            return entry;
    }
    return kAlgorithms.front();
}

// CRC-64/WE, as Wolfgang Ehrhardt's crc64.pas computes it (ECMA-182
// polynomial, not reflected, init and final XOR all ones). Written from the
// published parameters, not translated.
constexpr quint64 kCrc64Polynomial = 0x42F0E1EBA9EA3693ULL;

const std::array<quint64, 256> &crc64Table()
{
    static const std::array<quint64, 256> table = [] {
        std::array<quint64, 256> t{};
        for (quint64 i = 0; i < 256; ++i) {
            quint64 c = i << 56;
            for (int bit = 0; bit < 8; ++bit)
                c = (c & (1ULL << 63)) ? (c << 1) ^ kCrc64Polynomial : c << 1;
            t[i] = c;
        }
        return t;
    }();
    return table;
}

} // namespace

struct Checksum::State
{
    Algorithm algorithm = Algorithm::None;
    quint64 value = 0; // Adler-32, CRC32, CRC64
    std::unique_ptr<Botan::HashFunction> hash;
};

std::optional<Algorithm> algorithmFromCode(quint8 code)
{
    for (const AlgorithmInfo &entry : kAlgorithms) {
        if (quint8(entry.algorithm) == code)
            return entry.algorithm;
    }
    return std::nullopt;
}

QString algorithmName(Algorithm algorithm)
{
    return QString::fromLatin1(info(algorithm).name);
}

int tagSize(Algorithm algorithm)
{
    return info(algorithm).tagSize;
}

Checksum::Checksum(Algorithm algorithm)
    : m_state(std::make_unique<State>())
{
    m_state->algorithm = algorithm;
    switch (algorithm) {
    case Algorithm::None:
        break;
    case Algorithm::Adler32:
        m_state->value = adler32(0, nullptr, 0);
        break;
    case Algorithm::Crc32:
        m_state->value = crc32(0, nullptr, 0);
        break;
    case Algorithm::Crc64:
        m_state->value = ~0ULL;
        break;
    default:
        m_state->hash = Botan::HashFunction::create_or_throw(info(algorithm).botan);
        break;
    }
}

Checksum::~Checksum() = default;

void Checksum::update(const char *data, qsizetype size)
{
    const auto *bytes = reinterpret_cast<const unsigned char *>(data);
    switch (m_state->algorithm) {
    case Algorithm::None:
        break;
    case Algorithm::Adler32:
    case Algorithm::Crc32:
        // zlib takes uInt sizes.
        while (size > 0) {
            const uInt piece = uInt(std::min<qsizetype>(size, 1 << 30));
            m_state->value = m_state->algorithm == Algorithm::Adler32
                                 ? adler32(uLong(m_state->value), bytes, piece)
                                 : crc32(uLong(m_state->value), bytes, piece);
            bytes += piece;
            size -= piece;
        }
        break;
    case Algorithm::Crc64: {
        const std::array<quint64, 256> &table = crc64Table();
        quint64 c = m_state->value;
        for (qsizetype i = 0; i < size; ++i)
            c = table[((c >> 56) ^ bytes[i]) & 0xFF] ^ (c << 8);
        m_state->value = c;
        break;
    }
    default:
        m_state->hash->update(bytes, size_t(size));
        break;
    }
}

QByteArray Checksum::final()
{
    switch (m_state->algorithm) {
    case Algorithm::None:
        return {};
    case Algorithm::Adler32:
    case Algorithm::Crc32: {
        QByteArray tag(4, '\0');
        qToLittleEndian(quint32(m_state->value), tag.data());
        return tag;
    }
    case Algorithm::Crc64: {
        QByteArray tag(8, '\0');
        qToLittleEndian(~m_state->value, tag.data());
        return tag;
    }
    default: {
        const auto digest = m_state->hash->final();
        return QByteArray(reinterpret_cast<const char *>(digest.data()), qsizetype(digest.size()));
    }
    }
}

} // namespace ceazip::pea
