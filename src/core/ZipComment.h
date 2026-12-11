// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: zip archive comments
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (readzipcomment, writezipcomment)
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

#include <QByteArray>
#include <QString>

#include <optional>

namespace ceazip::core {

// A zip archive's comment, as read from its end of central directory
// record.
struct ZipComment
{
    qint64 position = 0; // Of the record's 2-byte comment length.
    QByteArray bytes; // As stored.

    // As UTF-8, as PeaZip shows it.
    QString text() const { return QString::fromUtf8(bytes); }
    bool operator==(const ZipComment &) const = default;
};

// The comment of a zip archive (a single file, not volumes): the end of
// central directory record whose comment reaches the end of the file, in
// its last 65557 bytes. nullopt when there is none, or the file cannot be
// read.
std::optional<ZipComment> readZipComment(const QString &path);

// What is stored for text: UTF-8, cut to at most 65535 bytes between
// characters.
QByteArray zipCommentBytes(const QString &text);

enum class CommentWrite {
    Written,
    Unchanged, // The same comment: nothing written.
    Changed, // The archive's comment is no longer old: left alone.
    Refused, // A comment holding the record's signature: not written.
    Failed, // Could not be written; the archive is as it was.
    Damaged, // Failed part way, and the old comment could not be put back.
};

// Replaces the comment read as old with comment (at most 65535 bytes, and
// without the record's signature "PK\5\6"), in
// place: the length, the bytes, and the file cut after them; flushed to
// the disk.
CommentWrite writeZipComment(const QString &path, const ZipComment &old, const QByteArray &comment);

} // namespace ceazip::core
