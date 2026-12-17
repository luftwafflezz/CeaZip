// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: raw file split and join (PeaZip's RFS and RFJ)
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (rfs_procedure, rfj_procedure) and rfs_utils.pas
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

#include "pea/RawSplit.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <memory>

namespace ceazip::pea {

namespace {

constexpr qint64 kBuffer = 65535; // pea.pas's sbuf1

QString tr(const char *text)
{
    return QCoreApplication::translate("RawSplit", text);
}

// rfs_create_checkfile_hdr: "rfs" and the algorithm's code.
QByteArray checkHeader(Algorithm algorithm)
{
    return QByteArray("rfs") + char(quint8(algorithm));
}

// "name", then "name - 1.ext"... free in its folder (getactualname).
QString freePath(const QString &path)
{
    if (!QFileInfo::exists(path))
        return path;
    const QFileInfo info(path);
    const QString dir = info.path() + QLatin1Char('/');
    const QString suffix = info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix();
    const QString stem = info.fileName().chopped(suffix.size());
    for (int n = 1;; ++n) {
        const QString candidate = dir + stem + QStringLiteral(" - %1").arg(n) + suffix;
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
}

// Files made by one task: removed unless kept.
class Made
{
public:
    ~Made()
    {
        if (m_keep)
            return;
        for (const QString &path : std::as_const(m_paths))
            QFile::remove(path);
    }

    // Opens path as a new file (never an existing one); nullptr on failure.
    std::unique_ptr<QFile> create(const QString &path, QString *error)
    {
        auto file = std::make_unique<QFile>(path);
        if (!file->open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            *error = QFileInfo::exists(path) ? tr("%1 exists; it is not overwritten.").arg(path)
                                             : tr("Cannot create %1: %2").arg(path, file->errorString());
            return nullptr;
        }
        m_paths << path;
        return file;
    }

    void keep() { m_keep = true; }

private:
    QStringList m_paths;
    bool m_keep = false;
};

} // namespace

QString rawVolumeName(const QString &base, int number)
{
    return base + QLatin1Char('.') + QStringLiteral("%1").arg(number, 3, 10, QLatin1Char('0'));
}

SplitResult splitFile(const SplitOptions &options)
{
    SplitResult result;
    QFile input(options.input);
    if (!QFileInfo(options.input).isFile() || !input.open(QIODevice::ReadOnly)) {
        result.error = tr("Cannot read %1.").arg(options.input);
        return result;
    }
    const qint64 size = input.size();
    if (size == 0) {
        result.error = tr("%1 is empty: there is nothing to split.").arg(options.input);
        return result;
    }
    const qint64 volumeSize = options.volumeSize > 0 ? std::min(options.volumeSize, size) : size;
    const qint64 count = (size + volumeSize - 1) / volumeSize;
    const bool checked = options.algorithm != Algorithm::None;

    // Refuse before writing anything if a name is taken.
    QStringList names;
    for (qint64 n = 1; n <= count; ++n)
        names << rawVolumeName(options.output, int(n));
    const QString checkName = checked ? options.output + QStringLiteral(".check") : QString();
    // name.check is taken unchecked too: one left there would be read with
    // these volumes.
    for (const QString &name : names + QStringList{options.output + QStringLiteral(".check")}) {
        if (QFileInfo::exists(name)) {
            result.error = tr("%1 exists; it is not overwritten.").arg(name);
            return result;
        }
    }

    Made made;
    std::unique_ptr<QFile> check;
    if (checked) {
        check = made.create(checkName, &result.error);
        if (!check)
            return result;
        if (check->write(checkHeader(options.algorithm)) != 4) {
            result.error = tr("Cannot write %1: %2").arg(checkName, check->errorString());
            return result;
        }
    }
    QByteArray buffer(kBuffer, Qt::Uninitialized);
    qint64 done = 0;
    for (const QString &name : std::as_const(names)) {
        std::unique_ptr<QFile> volume = made.create(name, &result.error);
        if (!volume)
            return result;
        Checksum checksum(options.algorithm);
        qint64 left = std::min(volumeSize, size - done);
        while (left > 0) {
            if (options.progress && !options.progress(done, size)) {
                result.stopped = true;
                return result;
            }
            const qint64 read = input.read(buffer.data(), std::min(left, kBuffer));
            if (read <= 0) {
                result.error = read < 0 ? tr("Cannot read %1: %2").arg(options.input, input.errorString())
                                        : tr("%1 got shorter while it was read.").arg(options.input);
                return result;
            }
            if (volume->write(buffer.constData(), read) != read) {
                result.error = tr("Cannot write %1: %2").arg(name, volume->errorString());
                return result;
            }
            checksum.update(buffer.constData(), read);
            left -= read;
            done += read;
        }
        if (!volume->flush()) {
            result.error = tr("Cannot write %1: %2").arg(name, volume->errorString());
            return result;
        }
        const QByteArray tag = checksum.final();
        result.tags << tag;
        if (check && check->write(tag) != tag.size()) {
            result.error = tr("Cannot write %1: %2").arg(checkName, check->errorString());
            return result;
        }
    }
    if (check && !check->flush()) {
        result.error = tr("Cannot write %1: %2").arg(checkName, check->errorString());
        return result;
    }
    if (options.progress && !options.progress(size, size)) {
        result.stopped = true;
        return result;
    }
    made.keep();
    result.volumes = names;
    result.checkFile = checkName;
    return result;
}

JoinResult joinFile(const JoinOptions &options)
{
    JoinResult result;
    if (!options.firstVolume.endsWith(QStringLiteral(".001")) || !QFileInfo(options.firstVolume).isFile()) {
        result.error = tr("Choose the .001 file to join the parts.");
        return result;
    }
    const QString base = options.firstVolume.chopped(4);
    // Raw volumes say nothing of how many there are: all of them are
    // expected beside the first, numbered without gaps.
    QStringList volumes;
    qint64 total = 0;
    for (int n = 1; QFileInfo(rawVolumeName(base, n)).isFile(); ++n) {
        volumes << rawVolumeName(base, n);
        total += QFileInfo(volumes.last()).size();
    }

    QFile check(base + QStringLiteral(".check"));
    if (check.open(QIODevice::ReadOnly)) {
        const QByteArray header = check.read(4);
        const std::optional<Algorithm> algorithm =
            header.size() == 4 && header.startsWith("rfs") ? algorithmFromCode(quint8(header.at(3)))
                                                           : std::nullopt;
        if (algorithm)
            result.algorithm = *algorithm;
    }

    Made made;
    const QString output = freePath(options.output.isEmpty() ? base : options.output);
    std::unique_ptr<QFile> out = made.create(output, &result.error);
    if (!out)
        return result;
    QByteArray buffer(kBuffer, Qt::Uninitialized);
    qint64 done = 0;
    for (int i = 0; i < volumes.size(); ++i) {
        QFile volume(volumes.at(i));
        if (!volume.open(QIODevice::ReadOnly)) {
            result.error = tr("Cannot read %1: %2").arg(volumes.at(i), volume.errorString());
            return result;
        }
        Checksum checksum(result.algorithm);
        for (;;) {
            if (options.progress && !options.progress(done, total)) {
                result.stopped = true;
                return result;
            }
            const qint64 read = volume.read(buffer.data(), kBuffer);
            if (read < 0) {
                result.error = tr("Cannot read %1: %2").arg(volumes.at(i), volume.errorString());
                return result;
            }
            if (read == 0)
                break;
            if (out->write(buffer.constData(), read) != read) {
                result.error = tr("Cannot write %1: %2").arg(output, out->errorString());
                return result;
            }
            checksum.update(buffer.constData(), read);
            done += read;
        }
        if (result.algorithm != Algorithm::None) {
            const QByteArray tag = checksum.final();
            if (check.read(tag.size()) != tag)
                result.badVolumes << i + 1;
        }
    }
    if (!out->flush()) {
        result.error = tr("Cannot write %1: %2").arg(output, out->errorString());
        return result;
    }
    if (options.progress && !options.progress(total, total)) {
        result.stopped = true;
        return result;
    }
    // pea stops at the first missing name; the volumes after a gap, or
    // name.check's count of tags, tell that the file is not whole.
    qint64 expected = volumes.size();
    if (result.algorithm != Algorithm::None && check.size() > 4)
        expected = std::max<qint64>(expected, (check.size() - 4) / tagSize(result.algorithm));
    const QFileInfo baseInfo(base);
    const QString prefix = baseInfo.fileName() + QLatin1Char('.');
    // Compared here, not as a pattern: '[' or '*' in a name is a name; and
    // hidden names too.
    const QStringList names = QDir(baseInfo.absolutePath()).entryList(QDir::Files | QDir::Hidden | QDir::System);
    for (const QString &name : names) {
        if (!name.startsWith(prefix))
            continue;
        bool number = false;
        const qint64 n = name.mid(prefix.size()).toLongLong(&number);
        if (number && name.size() - prefix.size() >= 3 && rawVolumeName(base, int(n)).endsWith(name))
            expected = std::max(expected, n);
    }
    for (qint64 n = volumes.size() + 1; n <= expected; ++n) {
        if (!QFileInfo(rawVolumeName(base, int(n))).isFile())
            result.missingVolumes << int(n);
    }
    made.keep();
    result.output = output;
    result.volumes = int(volumes.size());
    return result;
}

} // namespace ceazip::pea
