// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the password manager's file
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (loadpm, savepm) and unitpm.pas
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

#include <QList>
#include <QString>

namespace ceazip::pea {

// A saved password and what it is for.
struct PasswordEntry
{
    QString password;
    QString description;
    bool operator==(const PasswordEntry &) const = default;
};

enum class PasswordListStatus {
    Ok,
    Missing, // No file yet.
    NotAList, // Not PeaZip's password list.
    WrongPassword, // Wrong master password or keyfile.
    Damaged, // Read, but its tag does not match: changed or cut off.
    Unreadable,
};

struct PasswordListResult
{
    PasswordListStatus status = PasswordListStatus::Missing;
    QList<PasswordEntry> entries; // Also when Damaged, as PeaZip shows them.
};

// PeaZip's password manager file ("pm" in its configuration folder): the
// FCA header (fcaes256's TFCA256Hdr: 0xFC, 0xA5, salt, verifier), the list
// as text encrypted with AES-256 in EAX mode, the 16-byte tag. The key
// comes from masterKey (core::Secret::combined(): the keyfile's hash, then
// the password), cut to 255 bytes as PeaZip's Str255 does.
PasswordListResult readPasswordList(const QString &path, const QString &masterKey);

// Writes the list (whole or not at all, readable by its owner only, through
// a link to the file it points to, making the folder if needed) with
// a new random salt. Line breaks in entries become spaces; entries with
// no password are left out, as they would end the list.
bool writePasswordList(const QString &path, const QString &masterKey, const QList<PasswordEntry> &entries);

} // namespace ceazip::pea
