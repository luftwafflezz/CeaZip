// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: passwords and keyfiles
//
// Translated to C++/Qt 6 from PeaZip's pea_utils.pas (prepend_keyfile)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "core/Secret.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>

namespace ceazip::core {

namespace {

// prepend_keyfile's reads: sbuf of 32767 bytes, until a short read or
// more than 100 MiB read.
constexpr qint64 kRead = 32767;
constexpr qint64 kLimit = 100 * 1024 * 1024;

} // namespace

std::optional<QString> keyfileHash(const QString &path)
{
    if (!QFileInfo(path).isFile())
        return std::nullopt;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 total = 0;
    while (total <= kLimit) {
        const QByteArray block = file.read(kRead);
        if (block.isEmpty() && file.error() != QFileDevice::NoError)
            return std::nullopt;
        hash.addData(block);
        total += block.size();
        if (block.size() != kRead)
            break;
    }
    return QString::fromLatin1(hash.result().toBase64());
}

std::optional<Secret> makeSecret(const QString &password, const QString &keyfile)
{
    // Absolute: a task may run elsewhere, and ceazip-pea reads a keyfile
    // named "nokeyfile" as none.
    Secret secret{password, keyfile.isEmpty() ? QString() : QFileInfo(keyfile).absoluteFilePath(), QString()};
    if (keyfile.isEmpty())
        return secret;
    const std::optional<QString> hash = keyfileHash(keyfile);
    if (!hash)
        return std::nullopt;
    secret.keyfileHash = *hash;
    return secret;
}

} // namespace ceazip::core
