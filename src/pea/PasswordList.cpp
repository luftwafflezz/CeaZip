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

#include "pea/PasswordList.h"

#include "pea/PeaCipher.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUtf8StringView>

#include <algorithm>

#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>

namespace ceazip::pea {

namespace {

// fcaes256's TFCA256Hdr (16 bytes) and TFCA256_AuthBlock (16 bytes).
constexpr qsizetype kHeader = 16;
constexpr qsizetype kTag = 16;
// EAX256, as pea's code for it: one AES-256 in EAX mode, keys from
// FCA_EAX256_init (PBKDF2-Whirlpool, 1000 rounds).
constexpr quint8 kEax256 = 0x41;

// FCA_EAX256_initS takes the password as a Str255.
QByteArray material(const QString &masterKey)
{
    return masterKey.toUtf8().left(255);
}

// loadpm's checks of the header.
bool isListHeader(const QByteArray &header)
{
    const auto flags = quint8(header.at(1));
    return quint8(header.at(0)) == 0xFC && (flags & 0xF0) == 0xA0 && (flags & 0x02) == 0 && (flags & 0x04) != 0;
}

// loadpm's reading of the text: a password line, a description line and
// three free lines for each entry, until an empty password.
QList<PasswordEntry> parse(const QByteArray &text)
{
    QByteArray unified = text;
    unified.replace("\r\n", "\n").replace('\r', '\n');
    const QList<QByteArray> lines = unified.split('\n');
    QList<PasswordEntry> entries;
    for (qsizetype i = 0; i < lines.size(); i += 5) {
        if (lines.at(i).isEmpty())
            break;
        entries.append({QString::fromUtf8(lines.at(i)), QString::fromUtf8(lines.value(i + 1))});
    }
    return entries;
}

QString oneLine(const QString &text)
{
    QString line = text;
    line.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
    // Also the Unicode line and paragraph separators.
    for (const QChar c : {QChar(u'\r'), QChar(u'\n'), QChar(0x2028), QChar(0x2029)})
        line.replace(c, QLatin1Char(' '));
    return line;
}

// UTF-8 without control characters other than tab and line ends.
bool looksLikeText(const QByteArray &data)
{
    if (!QUtf8StringView(data).isValidUtf8())
        return false;
    return std::none_of(data.cbegin(), data.cend(), [](char c) {
        const auto b = quint8(c);
        return (b < 0x20 && b != '\t' && b != '\r' && b != '\n') || b == 0x7F;
    });
}

// savepm's text.
QByteArray text(const QList<PasswordEntry> &entries)
{
    QByteArray text;
    for (const PasswordEntry &entry : entries) {
        const QString password = oneLine(entry.password);
        if (password.isEmpty())
            continue;
        text += password.toUtf8() + "\r\n" + oneLine(entry.description).toUtf8() + "\r\n\r\n\r\n\r\n";
    }
    return text;
}

// Whole or not at all, and readable by its owner only from the start
// (mkstemp makes the file 0600; QSaveFile would copy an older file's
// permissions).
bool writeOwnerOnly(const QString &given, const QByteArray &data)
{
    // Through a link, to the file it points to: the link stays.
    const QFileInfo link(given);
    const QString path = link.isSymLink() ? link.symLinkTarget() : given;
    const QString folder = QFileInfo(path).absolutePath();
    if (!QFileInfo(folder).isDir()) {
        if (!QDir().mkpath(folder))
            return false;
        QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    QByteArray temporary = QFile::encodeName(path) + ".XXXXXX";
    const int fd = ::mkstemp(temporary.data());
    if (fd < 0)
        return false;
    const char *bytes = data.constData();
    qsizetype left = data.size();
    bool ok = true;
    while (ok && left > 0) {
        const ssize_t n = ::write(fd, bytes, size_t(left));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            ok = false;
            break;
        }
        bytes += n;
        left -= n;
    }
    ok = ::fsync(fd) == 0 && ok;
    ok = ::close(fd) == 0 && ok;
    if (ok)
        ok = ::rename(temporary.constData(), QFile::encodeName(path).constData()) == 0;
    if (!ok) {
        ::unlink(temporary.constData());
        return false;
    }
    // The rename itself on the disk too.
    const int dir = ::open(QFile::encodeName(folder).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dir >= 0) {
        ::fsync(dir);
        ::close(dir);
    }
    return true;
}

} // namespace

PasswordListResult readPasswordList(const QString &path, const QString &masterKey)
{
    PasswordListResult result;
    QFile file(path);
    if (!file.exists())
        return result;
    if (!file.open(QIODevice::ReadOnly)) {
        result.status = PasswordListStatus::Unreadable;
        return result;
    }
    QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        result.status = PasswordListStatus::Unreadable;
        return result;
    }
    if (data.size() < kHeader + kTag || !isListHeader(data.left(kHeader))) {
        result.status = PasswordListStatus::NotAList;
        return result;
    }
    const QByteArray header = data.left(kHeader);
    const QByteArray tag = data.right(kTag);
    QByteArray body = data.mid(kHeader, data.size() - kHeader - kTag);
    data.fill(0);
    const std::unique_ptr<StreamCipher> cipher = StreamCipher::create(kEax256, 0);
    QByteArray key = material(masterKey);
    const StreamCipher::Opened opened = cipher->open(key, header, [] { return true; });
    key.fill(0);
    if (opened != StreamCipher::Opened::Yes) {
        result.status = PasswordListStatus::WrongPassword;
        return result;
    }
    cipher->decrypt(&body);
    result.status = cipher->tag() == tag ? PasswordListStatus::Ok : PasswordListStatus::Damaged;
    // One wrong password in 65536 passes the 2-byte verifier: what it
    // decrypts is not text, unlike a list changed or cut off.
    if (result.status == PasswordListStatus::Damaged && !looksLikeText(body)) {
        body.fill(0);
        result.status = PasswordListStatus::WrongPassword;
        return result;
    }
    result.entries = parse(body);
    body.fill(0);
    return result;
}

bool writePasswordList(const QString &path, const QString &masterKey, const QList<PasswordEntry> &entries)
{
    const std::unique_ptr<StreamCipher> cipher = StreamCipher::create(kEax256, 0);
    QByteArray key = material(masterKey);
    const std::optional<QByteArray> sealed = cipher->seal(key, [] { return true; });
    key.fill(0);
    if (!sealed)
        return false;
    // pea's subheader leaves the first two bytes zero; the list has
    // FCA_EAX256_init's signature and flags there.
    QByteArray header = *sealed;
    header[0] = char(0xFC);
    header[1] = char(0xA5);
    QByteArray body = text(entries);
    cipher->encrypt(&body);
    const QByteArray all = header + body + cipher->tag();
    return writeOwnerOnly(path, all);
}

} // namespace ceazip::pea
