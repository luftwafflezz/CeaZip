// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: deleting and secure deleting files and folders (PeaZip's WIPE)
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (wipe, wipefixed)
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

#include "pea/SecureDelete.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>

#include <array>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ceazip::pea {

namespace {

constexpr qint64 kBuffer = 65536;

QString tr(const char *text)
{
    return QCoreApplication::translate("SecureDelete", text);
}

struct LevelInfo
{
    WipeLevel level;
    const char *name;
};

constexpr std::array kLevels{
    LevelInfo{WipeLevel::Quick, "QUICK"},       LevelInfo{WipeLevel::Recycle, "RECYCLE"},
    LevelInfo{WipeLevel::Zero, "ZERO"},         LevelInfo{WipeLevel::One, "ONE"},
    LevelInfo{WipeLevel::VeryFast, "VERY_FAST"}, LevelInfo{WipeLevel::Fast, "FAST"},
    LevelInfo{WipeLevel::Medium, "MEDIUM"},     LevelInfo{WipeLevel::Slow, "SLOW"},
    LevelInfo{WipeLevel::VerySlow, "VERY_SLOW"}, LevelInfo{WipeLevel::Header, "HEADER"},
};

// pea's nlevel: 0 delete, 1-5 passes and renames.
int strength(WipeLevel level)
{
    switch (level) {
    case WipeLevel::Quick:
    case WipeLevel::Recycle:
        return 0;
    case WipeLevel::Fast:
        return 2;
    case WipeLevel::Medium:
        return 3;
    case WipeLevel::Slow:
        return 4;
    case WipeLevel::VerySlow:
        return 5;
    default:
        return 1;
    }
}

QString systemError()
{
    return QString::fromLocal8Bit(std::strerror(errno));
}

class Wiper
{
public:
    Wiper(WipeLevel level, const RawProgress &progress, WipeResult *result)
        : m_level(level)
        , m_progress(progress)
        , m_result(result)
    {
    }

    void setTotal(qint64 total) { m_total = total; }

    // Deletes path (lstat: a link is the link). false when stopped.
    bool remove(const QString &path)
    {
        struct stat st {};
        if (::lstat(QFile::encodeName(path).constData(), &st) != 0) {
            m_result->failed << tr("%1: %2").arg(path, systemError());
            return true;
        }
        if (S_ISDIR(st.st_mode))
            return removeFolder(path);
        if (S_ISLNK(st.st_mode))
            return unlinkCounted(path);
        if (!S_ISREG(st.st_mode)) {
            m_result->failed << tr("%1: not a file or a folder; left").arg(path);
            return true;
        }
        return removeFile(path, st);
    }

private:
    bool step(qint64 bytes)
    {
        m_done += bytes;
        if (m_progress && !m_progress(m_done, m_total)) {
            m_result->stopped = true;
            return false;
        }
        return true;
    }

    bool unlinkCounted(const QString &path)
    {
        if (::unlink(QFile::encodeName(path).constData()) != 0)
            m_result->failed << tr("%1: %2").arg(path, systemError());
        else
            ++m_result->files;
        return step(0);
    }

    bool removeFolder(const QString &path)
    {
        const QFileInfo info(path);
        if (!info.isReadable() || !info.isExecutable()) {
            m_result->failed << tr("%1: cannot be listed; left").arg(path);
            return true;
        }
        const QStringList entries =
            QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QString &entry : entries) {
            if (!remove(path + QLatin1Char('/') + entry))
                return false;
        }
        // Not renamed unless it can go: a folder left keeps its name.
        if (!QDir(path).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
            m_result->failed << tr("%1: not all it holds could be deleted; left").arg(path);
            return true;
        }
        // wipe: the folder's name is renamed away too.
        const QString last = renameAway(path, strength(m_level));
        if (::rmdir(QFile::encodeName(last).constData()) != 0) {
            m_result->failed << tr("%1: %2").arg(path, systemError());
            return true;
        }
        ++m_result->folders;
        return step(0);
    }

    // Renames path count times to random names in its folder; the name it
    // ends with (path itself when renaming fails or count is 0).
    QString renameAway(const QString &path, int count)
    {
        QString current = path;
        const QString folder = QFileInfo(path).absolutePath() + QLatin1Char('/');
        for (int i = 0; i < count; ++i) {
            const QString next = folder + QString::number(QRandomGenerator::system()->bounded(1, INT_MAX));
            if (QFileInfo::exists(next) || QFileInfo(next).isSymLink())
                continue;
            if (::rename(QFile::encodeName(current).constData(), QFile::encodeName(next).constData()) != 0)
                break;
            current = next;
        }
        return current;
    }

    bool removeFile(const QString &path, const struct stat &st)
    {
        const int level = strength(m_level);
        if (level == 0)
            return unlinkCounted(path);
        if (st.st_nlink > 1) {
            m_result->failed << tr("%1: has other hard links; overwriting would destroy them too, left")
                                    .arg(path);
            return true;
        }
        const int fd = ::open(QFile::encodeName(path).constData(), O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) {
            m_result->failed << tr("%1: %2").arg(path, systemError());
            return true;
        }
        const qint64 size = st.st_size;
        bool ok = true;
        bool going = true;
        // wipe: zeros and ones first from MEDIUM on, then random passes.
        int randomPasses = level;
        if (m_level == WipeLevel::Zero || m_level == WipeLevel::One) {
            ok = overwrite(fd, size, m_level == WipeLevel::Zero ? 0x00 : 0xFF, &going);
            randomPasses = 0;
        } else if (level > 2) {
            ok = overwrite(fd, size, 0x00, &going) && going && overwrite(fd, size, 0xFF, &going);
            randomPasses = level - 2;
        }
        for (int pass = 0; ok && going && pass < randomPasses; ++pass)
            ok = overwrite(fd, m_level == WipeLevel::Header ? std::min<qint64>(size, kBuffer) : size, -1, &going);
        if (ok && going && level > 2) {
            // Masks the size: a random 1 B to 4 KiB x passes.
            const qint64 masked = 1 + QRandomGenerator::system()->bounded(qint64(4096) * randomPasses);
            ok = ::ftruncate(fd, 0) == 0 && overwrite(fd, masked, -1, &going);
        }
        const int savedErrno = errno;
        ::close(fd);
        if (!ok) {
            errno = savedErrno;
            m_result->failed << tr("%1: %2").arg(path, systemError());
            return true;
        }
        // Stopped part way: what is left is already damaged; it goes, as
        // pea's canceldelete does.
        const QString last = renameAway(path, level > 2 ? randomPasses : 0);
        if (::unlink(QFile::encodeName(last).constData()) != 0)
            m_result->failed << tr("%1: %2").arg(path, systemError());
        else
            ++m_result->files;
        if (!going) {
            m_result->stopped = true;
            return false;
        }
        return true;
    }

    // Writes size bytes of fill (-1: random) from the start, in place, and
    // flushes them to the disk.
    bool overwrite(int fd, qint64 size, int fill, bool *going)
    {
        if (::lseek(fd, 0, SEEK_SET) != 0)
            return false;
        QByteArray buffer(kBuffer, char(fill < 0 ? 0 : fill));
        qint64 written = 0;
        while (written < size) {
            const qint64 piece = std::min(kBuffer, size - written);
            if (fill < 0)
                QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(buffer.data()),
                                                      buffer.size() / qsizetype(sizeof(quint32)));
            const char *data = buffer.constData();
            qint64 left = piece;
            while (left > 0) {
                const ssize_t n = ::write(fd, data, size_t(left));
                if (n < 0) {
                    if (errno == EINTR)
                        continue;
                    return false;
                }
                data += n;
                left -= n;
            }
            written += piece;
            if (!step(piece)) {
                *going = false;
                m_result->stopped = false; // Set by the caller, after the file goes.
                break;
            }
        }
        return ::fsync(fd) == 0;
    }

    WipeLevel m_level;
    RawProgress m_progress;
    WipeResult *m_result;
    qint64 m_done = 0;
    qint64 m_total = 0;
};

// Bytes the level writes for path and what it holds (lstat, links not
// followed).
qint64 bytesToWrite(const QString &path, WipeLevel level)
{
    struct stat st {};
    if (::lstat(QFile::encodeName(path).constData(), &st) != 0)
        return 0;
    if (S_ISREG(st.st_mode)) {
        const int passes = strength(level);
        if (level == WipeLevel::Header)
            return std::min<qint64>(st.st_size, kBuffer);
        return qint64(st.st_size) * (level == WipeLevel::Zero || level == WipeLevel::One ? 1 : passes);
    }
    if (!S_ISDIR(st.st_mode))
        return 0;
    qint64 total = 0;
    const QStringList entries =
        QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const QString &entry : entries)
        total += bytesToWrite(path + QLatin1Char('/') + entry, level);
    return total;
}

} // namespace

QString wipeLevelName(WipeLevel level)
{
    for (const LevelInfo &info : kLevels) {
        if (info.level == level)
            return QString::fromLatin1(info.name);
    }
    return QString();
}

std::optional<WipeLevel> wipeLevelNamed(const QString &name)
{
    const QString upper = name.toUpper();
    if (upper == QStringLiteral("NONE"))
        return WipeLevel::Quick;
    for (const LevelInfo &info : kLevels) {
        if (upper == QLatin1String(info.name))
            return info.level;
    }
    return std::nullopt;
}

WipeResult wipe(const QStringList &paths, WipeLevel level, const RawProgress &progress)
{
    WipeResult result;
    if (level == WipeLevel::Recycle) {
        for (const QString &path : paths) {
            if (progress && !progress(0, 0)) {
                result.stopped = true;
                return result;
            }
            const bool folder = QFileInfo(path).isDir() && !QFileInfo(path).isSymLink();
            QFile file(path);
            if (!file.moveToTrash())
                result.failed << tr("%1: cannot be moved to the trash: %2").arg(path, file.errorString());
            else if (folder)
                ++result.folders;
            else
                ++result.files;
        }
        return result;
    }
    Wiper wiper(level, progress, &result);
    qint64 total = 0;
    for (const QString &path : paths)
        total += bytesToWrite(path, level);
    wiper.setTotal(total);
    for (const QString &path : paths) {
        if (!wiper.remove(QFileInfo(path).absoluteFilePath()))
            break;
    }
    return result;
}

} // namespace ceazip::pea
