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

#include "core/ZipComment.h"

#include <QFile>

#include <unistd.h>

namespace ceazip::core {

namespace {

constexpr qint64 kRecord = 22; // The record without its comment.
constexpr qint64 kMaxComment = 65535;

quint16 le16(const QByteArray &data, qsizetype at)
{
    return quint16(quint8(data.at(at)) | (quint8(data.at(at + 1)) << 8));
}

} // namespace

namespace {

// readzipcomment on an open file: in its last 65557 bytes, the first end
// of central directory record whose comment ends the file. The first, as
// PeaZip takes it: the real record comes before its comment, which may
// hold something that looks like one.
std::optional<ZipComment> findComment(QFile &file)
{
    const qint64 size = file.size();
    const qint64 start = std::max<qint64>(0, size - (kRecord + kMaxComment));
    if (!file.seek(start))
        return std::nullopt;
    const QByteArray tail = file.read(size - start);
    if (tail.size() != size - start)
        return std::nullopt;
    for (qsizetype at = 0; at + kRecord <= tail.size(); ++at) {
        if (tail.at(at) != 'P' || tail.at(at + 1) != 'K' || tail.at(at + 2) != 5 || tail.at(at + 3) != 6)
            continue;
        const quint16 length = le16(tail, at + 20);
        if (at + kRecord + length != tail.size())
            continue;
        return ZipComment{start + at + 20, tail.mid(at + kRecord, length)};
    }
    return std::nullopt;
}

// The length, then the comment, from position, and the file cut after.
bool putComment(QFile &file, qint64 position, const QByteArray &comment)
{
    QByteArray data;
    data += char(comment.size() & 0xFF);
    data += char((comment.size() >> 8) & 0xFF);
    data += comment;
    return file.seek(position) && file.write(data) == data.size() && file.flush()
        && file.resize(position + data.size());
}

} // namespace

std::optional<ZipComment> readZipComment(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    return findComment(file);
}

QByteArray zipCommentBytes(const QString &text)
{
    QByteArray bytes = text.toUtf8();
    if (bytes.size() <= kMaxComment)
        return bytes;
    qsizetype end = kMaxComment;
    // Not inside a character: back to the start of the one cut.
    while (end > 0 && (quint8(bytes.at(end)) & 0xC0) == 0x80)
        --end;
    bytes.truncate(end);
    return bytes;
}

CommentWrite writeZipComment(const QString &path, const ZipComment &old, const QByteArray &comment)
{
    if (comment == old.bytes)
        return CommentWrite::Unchanged;
    // Readers look for the record by its signature: one in the comment
    // could be taken for it.
    if (comment.contains(QByteArrayView("PK\x05\x06", 4)))
        return CommentWrite::Refused;
    if (comment.size() > kMaxComment)
        return CommentWrite::Failed;
    // Checked and written through the same open file: one put in its place
    // meanwhile is not written into.
    QFile file(path);
    // Unbuffered: after a failed write, nothing left over to fail again.
    if (!file.open(QIODevice::ReadWrite | QIODevice::Unbuffered))
        return CommentWrite::Failed;
    // writezipcomment checks the length and comment where they were read.
    if (findComment(file) != std::optional<ZipComment>(old))
        return CommentWrite::Changed;
    if (!putComment(file, old.position, comment) || ::fsync(file.handle()) != 0) {
        // Back as it was, if that can be written.
        file.unsetError();
        if (putComment(file, old.position, old.bytes) && ::fsync(file.handle()) == 0)
            return CommentWrite::Failed;
        return CommentWrite::Damaged;
    }
    return CommentWrite::Written;
}

} // namespace ceazip::core
