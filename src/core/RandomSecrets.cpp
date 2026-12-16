// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: random passwords and keyfiles
//
// Translated to C++/Qt 6 from PeaZip's unitkf.pas (gen_pw, ButtonKFClick)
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

#include "core/RandomSecrets.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QSaveFile>

#include <cerrno>
#include <sys/random.h>

namespace ceazip::core {

namespace {

// size bytes from the kernel's random number generator.
QByteArray randomBytes(qsizetype size)
{
    QByteArray bytes(size, Qt::Uninitialized);
    qsizetype done = 0;
    while (done < size) {
        const ssize_t got = getrandom(bytes.data() + done, size_t(size - done), 0);
        if (got < 0) {
            if (errno == EINTR)
                continue;
            qFatal("getrandom failed: %d", errno);
        }
        done += got;
    }
    return bytes;
}

QString alphabet(PasswordCharacters characters)
{
    QString all;
    for (char16_t c = 33; c < 127; ++c) {
        const bool letterOrDigit = (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || (c >= u'0' && c <= u'9');
        if (characters == PasswordCharacters::LettersAndDigits ? letterOrDigit : (c != u'"' && c != u'\''))
            all += QChar(c);
    }
    return all;
}

} // namespace

QString randomPassword(int length, PasswordCharacters characters)
{
    const QString all = alphabet(characters);
    // Bytes past the largest multiple of the alphabet's size are dropped,
    // so every character is as likely.
    const int limit = 256 - 256 % int(all.size());
    QString password;
    while (password.size() < length) {
        const QByteArray bytes = randomBytes(length * 2);
        for (char byte : bytes) {
            const int value = quint8(byte);
            if (value < limit && password.size() < length)
                password += all.at(value % all.size());
        }
    }
    return password;
}

bool writeKeyfile(const QString &path, QString *error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = file.errorString();
        return false;
    }
    // For its owner only, as a password is.
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    if (file.write(randomBytes(256)) != 256 || !file.commit()) {
        *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace ceazip::core
