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

#pragma once

#include <QString>

#include <optional>

namespace ceazip::core {

// What opens an encrypted archive: a password, a keyfile, or both.
struct Secret
{
    QString password;
    QString keyfile; // Its absolute path, or empty.
    QString keyfileHash; // keyfileHash(keyfile), made when it was chosen.

    bool isEmpty() const { return password.isEmpty() && keyfile.isEmpty(); }
    // For formats that take only a password (7z, zip, rar...): the
    // keyfile's hash before the password, as PeaZip's prepend_keyfile, so
    // the archives open in PeaZip with the same password and keyfile. PEA
    // takes the keyfile itself.
    QString combined() const { return keyfileHash + password; }
    // The password for PEA: with a keyfile and no password, "default", as
    // PeaZip and pea use then.
    QString peaPassword() const
    {
        return password.isEmpty() && !keyfile.isEmpty() ? QStringLiteral("default") : password;
    }
    bool operator==(const Secret &) const = default;
};

// Base64 of the SHA-256 of the keyfile's first 104887167 bytes (PeaZip
// reads it 32767 bytes at a time until past 100 MiB); nullopt when it
// cannot be read.
std::optional<QString> keyfileHash(const QString &path);

// The secret for a password and keyfile (path or empty); nullopt when the
// keyfile cannot be read.
std::optional<Secret> makeSecret(const QString &password, const QString &keyfile);

} // namespace ceazip::core
