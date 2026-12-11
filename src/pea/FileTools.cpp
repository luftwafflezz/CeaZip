// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: file hashing and comparing (PeaZip's CHECK and COMPARE)
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (check, compare)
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

#include "pea/FileTools.h"

#include "pea/Checksum.h"

#include <QCoreApplication>
#include <QFile>

#include <botan/hash.h>

#include <algorithm>
#include <array>
#include <memory>

namespace ceazip::pea {

namespace {

constexpr qint64 kBuffer = 65536;
constexpr qint64 kEd2kChunk = 9728000; // ed2k.pas's CHUNKSIZE, 9500 KiB
constexpr qint64 kMaxDifferences = 10000; // compare stops counting there

QString tr(const char *text)
{
    return QCoreApplication::translate("FileTools", text);
}

struct HashInfo
{
    Hash hash;
    const char *name;
};

constexpr std::array kHashes{
    HashInfo{Hash::Adler32, "ADLER32"},   HashInfo{Hash::Crc16, "CRC16"},       HashInfo{Hash::Crc24, "CRC24"},
    HashInfo{Hash::Crc32, "CRC32"},       HashInfo{Hash::Crc64, "CRC64"},       HashInfo{Hash::Ed2k, "ED2K"},
    HashInfo{Hash::Md4, "MD4"},           HashInfo{Hash::Md5, "MD5"},           HashInfo{Hash::Ripemd160, "RIPEMD160"},
    HashInfo{Hash::Sha1, "SHA1"},         HashInfo{Hash::Blake2s, "BLAKE2S"},   HashInfo{Hash::Sha256, "SHA256"},
    HashInfo{Hash::Sha3_256, "SHA3_256"}, HashInfo{Hash::Blake2b, "BLAKE2B"},   HashInfo{Hash::Sha512, "SHA512"},
    HashInfo{Hash::Sha3_512, "SHA3_512"}, HashInfo{Hash::Whirlpool, "WHIRLPOOL"},
};

// CRC-16 with the CCITT polynomial 0x1021, not reflected, starting from 0
// (crc16.pas's parameters; written from them, not translated).
quint16 crc16Update(quint16 crc, const char *data, qint64 size)
{
    static const std::array<quint16, 256> table = [] {
        std::array<quint16, 256> t{};
        for (int i = 0; i < 256; ++i) {
            quint16 c = quint16(i << 8);
            for (int bit = 0; bit < 8; ++bit)
                c = (c & 0x8000) ? quint16((c << 1) ^ 0x1021) : quint16(c << 1);
            t[i] = c;
        }
        return t;
    }();
    for (qint64 i = 0; i < size; ++i)
        crc = quint16((crc << 8) ^ table[((crc >> 8) ^ quint8(data[i])) & 0xFF]);
    return crc;
}

QByteArray reversed(const QByteArray &bytes)
{
    QByteArray out = bytes;
    std::reverse(out.begin(), out.end());
    return out;
}

// One algorithm's running state.
class Hasher
{
public:
    explicit Hasher(Hash hash)
        : m_hash(hash)
    {
        switch (hash) {
        case Hash::Crc16:
            break;
        case Hash::Crc24:
            m_botan = Botan::HashFunction::create_or_throw("CRC24");
            break;
        case Hash::Ed2k:
        case Hash::Md4:
            m_botan = Botan::HashFunction::create_or_throw("MD4");
            break;
        default:
            m_checksum = std::make_unique<Checksum>(volumeAlgorithm(hash));
            break;
        }
    }

    void update(const char *data, qint64 size)
    {
        if (m_hash == Hash::Crc16) {
            m_crc16 = crc16Update(m_crc16, data, size);
        } else if (m_hash == Hash::Ed2k) {
            // MD4 of each chunk of 9500 KiB.
            while (size > 0) {
                const qint64 piece = std::min(size, kEd2kChunk - m_chunkUsed);
                m_botan->update(reinterpret_cast<const uint8_t *>(data), size_t(piece));
                m_chunkUsed += piece;
                data += piece;
                size -= piece;
                if (m_chunkUsed == kEd2kChunk) {
                    m_chunks.push_back(m_botan->final_stdvec());
                    m_chunkUsed = 0;
                }
            }
        } else if (m_botan) {
            m_botan->update(reinterpret_cast<const uint8_t *>(data), size_t(size));
        } else {
            m_checksum->update(data, size);
        }
    }

    QString final(HashFormat format)
    {
        switch (m_hash) {
        case Hash::Crc16: {
            // The word as stored (low byte first); HEX shows the number.
            QByteArray stored;
            stored.append(char(m_crc16 & 0xFF)).append(char(m_crc16 >> 8));
            return show(stored, format, true);
        }
        case Hash::Crc24: {
            const std::vector<uint8_t> pgp = m_botan->final_stdvec(); // MSB first, 3 bytes
            const QByteArray msb(reinterpret_cast<const char *>(pgp.data()), qsizetype(pgp.size()));
            // pea shows CRC24 in upper case; its LSB form is the 32-bit
            // word as stored.
            if (format == HashFormat::Hex)
                return QString::fromLatin1(msb.toHex()).toUpper();
            if (format == HashFormat::Base64)
                return QString::fromLatin1(msb.toBase64());
            QByteArray word = reversed(msb);
            word.append('\0');
            return QString::fromLatin1(word.toHex()).toUpper();
        }
        case Hash::Ed2k:
            return ed2k(format);
        case Hash::Adler32:
        case Hash::Crc32:
            return show(m_checksum->final(), format, true);
        default:
            if (m_botan) {
                const std::vector<uint8_t> digest = m_botan->final_stdvec();
                return show(QByteArray(reinterpret_cast<const char *>(digest.data()), qsizetype(digest.size())),
                            format, false);
            }
            // CRC64 included: pea shows its two words as stored.
            return show(m_checksum->final(), format, false);
        }
    }

private:
    static Algorithm volumeAlgorithm(Hash hash)
    {
        switch (hash) {
        case Hash::Adler32:
            return Algorithm::Adler32;
        case Hash::Crc32:
            return Algorithm::Crc32;
        case Hash::Crc64:
            return Algorithm::Crc64;
        case Hash::Md5:
            return Algorithm::Md5;
        case Hash::Ripemd160:
            return Algorithm::Ripemd160;
        case Hash::Sha1:
            return Algorithm::Sha1;
        case Hash::Blake2s:
            return Algorithm::Blake2s;
        case Hash::Sha256:
            return Algorithm::Sha256;
        case Hash::Sha3_256:
            return Algorithm::Sha3_256;
        case Hash::Blake2b:
            return Algorithm::Blake2b;
        case Hash::Sha512:
            return Algorithm::Sha512;
        case Hash::Sha3_512:
            return Algorithm::Sha3_512;
        case Hash::Whirlpool:
            return Algorithm::Whirlpool;
        default:
            return Algorithm::None;
        }
    }

    // bytes as stored; a number (CRC, Adler-32) shows most significant
    // byte first in HEX.
    static QString show(const QByteArray &bytes, HashFormat format, bool number)
    {
        switch (format) {
        case HashFormat::Hex:
            return QString::fromLatin1(number ? reversed(bytes).toHex() : bytes.toHex());
        case HashFormat::LsbHex:
            return QString::fromLatin1(bytes.toHex());
        case HashFormat::Base64:
            return QString::fromLatin1(bytes.toBase64());
        }
        return QString();
    }

    // ed2k.pas's results: eDonkey hashes the chunks' MD4s (one chunk: its
    // MD4); eMule adds the MD4 of nothing when the size is a multiple of
    // the chunk. pea shows eMule's only when they differ.
    QString ed2k(HashFormat format)
    {
        auto bytes = [](const std::vector<uint8_t> &v) {
            return QByteArray(reinterpret_cast<const char *>(v.data()), qsizetype(v.size()));
        };
        std::vector<std::vector<uint8_t>> chunks = m_chunks;
        const bool partial = m_chunkUsed > 0 || chunks.empty();
        if (partial)
            chunks.push_back(m_botan->final_stdvec());
        auto combine = [this, &bytes](const std::vector<std::vector<uint8_t>> &list) {
            if (list.size() == 1)
                return bytes(list.front());
            for (const std::vector<uint8_t> &digest : list)
                m_botan->update(digest);
            return bytes(m_botan->final_stdvec());
        };
        const QByteArray donkey = combine(chunks);
        QString shown = show(donkey, format, false);
        if (!partial) {
            std::vector<std::vector<uint8_t>> mule = chunks;
            mule.push_back(m_botan->final_stdvec()); // MD4 of nothing
            shown += QStringLiteral(" / eMule: ") + show(combine(mule), format, false);
        }
        return shown;
    }

    Hash m_hash;
    std::unique_ptr<Checksum> m_checksum;
    std::unique_ptr<Botan::HashFunction> m_botan;
    quint16 m_crc16 = 0;
    qint64 m_chunkUsed = 0;
    std::vector<std::vector<uint8_t>> m_chunks;
};

} // namespace

QList<Hash> allHashes()
{
    QList<Hash> hashes;
    for (const HashInfo &info : kHashes)
        hashes << info.hash;
    return hashes;
}

QString hashName(Hash hash)
{
    for (const HashInfo &info : kHashes) {
        if (info.hash == hash)
            return QString::fromLatin1(info.name);
    }
    return QString();
}

std::optional<Hash> hashNamed(const QString &name)
{
    const QString upper = name.toUpper();
    if (upper == QStringLiteral("EDONKEY"))
        return Hash::Ed2k;
    if (upper == QStringLiteral("WHIRLPOOL512"))
        return Hash::Whirlpool;
    for (const HashInfo &info : kHashes) {
        if (upper == QLatin1String(info.name))
            return info.hash;
    }
    return std::nullopt;
}

std::optional<QStringList> hashFile(const QString &path, const QList<Hash> &hashes, HashFormat format,
                                    const RawProgress &progress, QString *error)
{
    error->clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = tr("Cannot read %1: %2").arg(path, file.errorString());
        return std::nullopt;
    }
    std::vector<std::unique_ptr<Hasher>> hashers;
    for (Hash hash : hashes)
        hashers.push_back(std::make_unique<Hasher>(hash));
    const qint64 total = file.size();
    QByteArray buffer(kBuffer, Qt::Uninitialized);
    qint64 done = 0;
    for (;;) {
        if (progress && !progress(done, total))
            return std::nullopt;
        const qint64 read = file.read(buffer.data(), kBuffer);
        if (read < 0) {
            *error = tr("Cannot read %1: %2").arg(path, file.errorString());
            return std::nullopt;
        }
        if (read == 0)
            break;
        for (const std::unique_ptr<Hasher> &hasher : hashers)
            hasher->update(buffer.constData(), read);
        done += read;
    }
    QStringList values;
    for (const std::unique_ptr<Hasher> &hasher : hashers)
        values << hasher->final(format);
    return values;
}

CompareResult compareFiles(const QString &a, const QString &b, const RawProgress &progress)
{
    CompareResult result;
    QFile fileA(a);
    QFile fileB(b);
    for (QFile *file : {&fileA, &fileB}) {
        if (!file->open(QIODevice::ReadOnly)) {
            result.error = tr("Cannot read %1: %2").arg(file->fileName(), file->errorString());
            return result;
        }
    }
    result.sizeA = fileA.size();
    result.sizeB = fileB.size();
    const qint64 total = std::min(result.sizeA, result.sizeB);
    QByteArray bufferA(kBuffer, Qt::Uninitialized);
    QByteArray bufferB(kBuffer, Qt::Uninitialized);
    qint64 done = 0;
    while (done < total) {
        if (progress && !progress(done, total)) {
            result.stopped = true;
            return result;
        }
        const qint64 want = std::min(kBuffer, total - done);
        const qint64 readA = fileA.read(bufferA.data(), want);
        const qint64 readB = fileB.read(bufferB.data(), want);
        if (readA != want || readB != want) {
            result.error = tr("Cannot read %1: %2")
                               .arg(readA != want ? a : b, (readA != want ? fileA : fileB).errorString());
            return result;
        }
        for (qint64 i = 0; i < want; ++i) {
            if (bufferA.at(i) == bufferB.at(i))
                continue;
            if (result.firstDifference < 0)
                result.firstDifference = done + i;
            if (++result.differences >= kMaxDifferences) {
                result.countStopped = true;
                return result;
            }
        }
        done += want;
    }
    return result;
}

} // namespace ceazip::pea
