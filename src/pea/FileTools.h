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

#pragma once

#include "pea/RawSplit.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace ceazip::pea {

// pea CHECK's algorithms, in its order.
enum class Hash {
    Adler32,
    Crc16,
    Crc24,
    Crc32,
    Crc64,
    Ed2k,
    Md4,
    Md5,
    Ripemd160,
    Sha1,
    Blake2s,
    Sha256,
    Sha3_256,
    Blake2b,
    Sha512,
    Sha3_512,
    Whirlpool,
};

QList<Hash> allHashes();
QString hashName(Hash hash); // pea's: "CRC32", "ED2K", "SHA3_256"...
// pea's names, case aside, and the ones PeaZip's window passes
// ("eDonkey", "Whirlpool512").
std::optional<Hash> hashNamed(const QString &name);

// pea's output modes: hexadecimal (CRCs and Adler-32 as numbers), the
// bytes as stored (LSBHEX), or Base64.
enum class HashFormat { Hex, LsbHex, Base64 };

// Hashes path with each algorithm in one read, as pea shows them. nullopt
// on failure (error set) or when progress stops it (error empty).
std::optional<QStringList> hashFile(const QString &path, const QList<Hash> &hashes, HashFormat format,
                                    const RawProgress &progress, QString *error);

struct CompareResult
{
    qint64 sizeA = 0;
    qint64 sizeB = 0;
    // Different bytes over the length both have; counting stops at 10000,
    // as pea's.
    qint64 differences = 0;
    bool countStopped = false;
    qint64 firstDifference = -1; // Offset, -1 for none.
    QString error;
    bool stopped = false;

    bool identical() const { return error.isEmpty() && !stopped && differences == 0 && sizeA == sizeB; }
};

CompareResult compareFiles(const QString &a, const QString &b, const RawProgress &progress);

} // namespace ceazip::pea
