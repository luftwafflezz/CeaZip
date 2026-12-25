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

#include "core/Trash.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>

#include <array>

#include <algorithm>
#include <memory>
#include <vector>

#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <linux/stat.h>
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

QString systemError(int error = errno)
{
    return QString::fromLocal8Bit(std::strerror(error));
}

// A descriptor, closed when it goes.
struct Fd
{
    int fd = -1;
    explicit Fd(int f)
        : fd(f)
    {
    }
    ~Fd()
    {
        if (fd >= 0)
            ::close(fd);
    }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
};

// Whether name in dirFd is where a file system is mounted (bind mounts of
// the same disk included, which st_dev does not tell).
bool mountRoot(int dirFd, const QByteArray &name)
{
    struct statx sx {};
    if (::statx(dirFd, name.constData(), AT_SYMLINK_NOFOLLOW, STATX_BASIC_STATS, &sx) != 0)
        return false;
    return (sx.stx_attributes_mask & STATX_ATTR_MOUNT_ROOT) && (sx.stx_attributes & STATX_ATTR_MOUNT_ROOT);
}

// Entries of an open folder, as raw bytes (names need not be UTF-8).
std::optional<QList<QByteArray>> entriesOf(int dirFd)
{
    const int copy = ::dup(dirFd);
    if (copy < 0)
        return std::nullopt;
    DIR *dir = ::fdopendir(copy);
    if (!dir) {
        ::close(copy);
        return std::nullopt;
    }
    ::rewinddir(dir);
    QList<QByteArray> names;
    while (const dirent *entry = ::readdir(dir)) {
        const QByteArray name(entry->d_name);
        if (name != "." && name != "..")
            names << name;
    }
    ::closedir(dir);
    return names;
}

// Everything works from open folders and names in them (openat,
// unlinkat...), never from paths, so a folder swapped for a link while it
// is wiped cannot lead anywhere else; and nothing on another file system
// than the input's is touched (as rm --one-file-system).
class Wiper
{
public:
    Wiper(WipeLevel level, const RawProgress &progress, WipeResult *result)
        : m_level(level)
        , m_progress(progress)
        , m_result(result)
    {
    }

    // Bytes the level writes below name in dirFd; the same walk, changing
    // nothing.
    qint64 count(int dirFd, const QByteArray &name, dev_t device, bool top = true)
    {
        struct stat st {};
        if (::fstatat(dirFd, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0 || st.st_dev != device)
            return 0;
        if (S_ISDIR(st.st_mode) && !top && mountRoot(dirFd, name))
            return 0;
        if (S_ISREG(st.st_mode))
            return st.st_nlink == 1 ? passBytes(st.st_size) : 0;
        if (!S_ISDIR(st.st_mode))
            return 0;
        const Fd folder(::openat(dirFd, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (folder.fd < 0)
            return 0;
        qint64 total = 0;
        if (const auto names = entriesOf(folder.fd)) {
            for (const QByteArray &entry : *names)
                total += count(folder.fd, entry, device, false);
        }
        return total;
    }

    void setTotal(qint64 total) { m_total = total; }

    // The next remove() is of an input itself (which may be a mount
    // point: the user chose it).
    void nextIsInput() { m_top = true; }

    // Deletes name in dirFd (shown as path). false when stopped.
    bool remove(int dirFd, const QByteArray &name, const QString &path, dev_t device)
    {
        struct stat st {};
        if (::fstatat(dirFd, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
            m_result->failed << tr("%1: %2").arg(path, systemError());
            return true;
        }
        if (st.st_dev != device || (S_ISDIR(st.st_mode) && !m_top && mountRoot(dirFd, name))) {
            m_result->failed << tr("%1: on another file system; left").arg(path);
            return true;
        }
        m_top = false;
        if (S_ISDIR(st.st_mode))
            return removeFolder(dirFd, name, path, st);
        if (S_ISLNK(st.st_mode) || S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode))
            return unlinkCounted(dirFd, name, path); // No data of their own.
        if (!S_ISREG(st.st_mode)) {
            m_result->failed << tr("%1: a device; left").arg(path);
            return true;
        }
        return removeFile(dirFd, name, path, st);
    }

private:
    qint64 passBytes(qint64 size) const
    {
        if (strength(m_level) == 0)
            return 0;
        if (m_level == WipeLevel::Header)
            return std::min<qint64>(size, kBuffer);
        if (m_level == WipeLevel::Zero || m_level == WipeLevel::One)
            return size;
        return size * strength(m_level);
    }

    bool step(qint64 bytes)
    {
        m_done += bytes;
        if (m_progress && !m_progress(std::min(m_done, m_total), m_total)) {
            m_stopping = true;
            return false;
        }
        return true;
    }

    bool stoppedNow()
    {
        m_result->stopped = true;
        return false;
    }

    bool unlinkCounted(int dirFd, const QByteArray &name, const QString &path)
    {
        if (::unlinkat(dirFd, name.constData(), 0) != 0)
            m_result->failed << tr("%1: %2").arg(path, systemError());
        else
            ++m_result->files;
        return step(0) || stoppedNow();
    }

    bool removeFolder(int dirFd, const QByteArray &name, const QString &path, const struct stat &st)
    {
        const Fd folder(::openat(dirFd, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        struct stat opened {};
        if (folder.fd < 0 || ::fstat(folder.fd, &opened) != 0) {
            m_result->failed << tr("%1: %2; left").arg(path, systemError());
            return true;
        }
        if (opened.st_dev != st.st_dev || opened.st_ino != st.st_ino) {
            m_result->failed << tr("%1: changed while it was deleted; left").arg(path);
            return true;
        }
        const auto names = entriesOf(folder.fd);
        if (!names) {
            m_result->failed << tr("%1: cannot be listed; left").arg(path);
            return true;
        }
        for (const QByteArray &entry : *names) {
            if (!remove(folder.fd, entry, path + QLatin1Char('/') + QFile::decodeName(entry), st.st_dev))
                return false;
        }
        // Not renamed unless it can go: a folder left keeps its name.
        const auto left = entriesOf(folder.fd);
        if (!left || !left->isEmpty()) {
            m_result->failed << tr("%1: not all it holds could be deleted; left").arg(path);
            return true;
        }
        const QByteArray last = renameAway(dirFd, name, strength(m_level));
        if (::unlinkat(dirFd, last.constData(), AT_REMOVEDIR) != 0) {
            const int error = errno;
            putBack(dirFd, last, name);
            m_result->failed << tr("%1: %2").arg(path, systemError(error));
            return true;
        }
        ++m_result->folders;
        return step(0) || stoppedNow();
    }

    // Renames name in dirFd count times to random names, never over
    // anything; the name it ends with.
    static QByteArray renameAway(int dirFd, const QByteArray &name, int count)
    {
        QByteArray current = name;
        for (int i = 0; i < count; ++i) {
            const QByteArray next = QByteArray::number(QRandomGenerator::system()->bounded(1, INT_MAX));
            if (::renameat2(dirFd, current.constData(), dirFd, next.constData(), RENAME_NOREPLACE) == 0)
                current = next;
        }
        return current;
    }

    // After a failed delete: back under its own name, if that is free.
    static void putBack(int dirFd, const QByteArray &now, const QByteArray &name)
    {
        if (now != name)
            ::renameat2(dirFd, now.constData(), dirFd, name.constData(), RENAME_NOREPLACE);
    }

    bool removeFile(int dirFd, const QByteArray &name, const QString &path, const struct stat &st)
    {
        const int level = strength(m_level);
        if (level == 0)
            return unlinkCounted(dirFd, name, path);
        if (st.st_nlink > 1) {
            m_result->failed << tr("%1: has other hard links; overwriting would destroy them too, left").arg(path);
            return true;
        }
        int fd = ::openat(dirFd, name.constData(), O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
        // Read-only (all of .git/objects): its owner may write it after
        // all, as PeaZip clears the read-only attribute first. Changed
        // through a handle on the file looked at (not its name, which could
        // be a link by now), and put back if it is not wiped.
        int made = -1;
        if (fd < 0 && errno == EACCES && st.st_uid == ::geteuid() && S_ISREG(st.st_mode)) {
            made = ::openat(dirFd, name.constData(), O_PATH | O_NOFOLLOW | O_CLOEXEC);
            struct stat held {};
            if (made >= 0 && ::fstat(made, &held) == 0 && held.st_dev == st.st_dev && held.st_ino == st.st_ino
                && S_ISREG(held.st_mode)) {
                const QByteArray self = "/proc/self/fd/" + QByteArray::number(made);
                if (::chmod(self.constData(), (st.st_mode & 07777) | S_IWUSR) == 0)
                    fd = ::openat(dirFd, name.constData(), O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
            }
        }
        const Fd writable(made);
        auto restoreMode = [&writable, &st]() {
            if (writable.fd >= 0) {
                const QByteArray self = "/proc/self/fd/" + QByteArray::number(writable.fd);
                (void)!::chmod(self.constData(), st.st_mode & 07777);
            }
        };
        const Fd file(fd);
        struct stat opened {};
        if (file.fd < 0 || ::fstat(file.fd, &opened) != 0) {
            m_result->failed << tr("%1: %2").arg(path, systemError());
            restoreMode();
            return true;
        }
        // The file opened is the one looked at, still with one name.
        if (opened.st_dev != st.st_dev || opened.st_ino != st.st_ino || opened.st_nlink != 1) {
            m_result->failed << tr("%1: changed while it was deleted; left").arg(path);
            restoreMode();
            return true;
        }
        const qint64 size = opened.st_size;
        bool ok = true;
        // wipe: zeros and ones first from MEDIUM on, then random passes.
        int randomPasses = level;
        if (m_level == WipeLevel::Zero || m_level == WipeLevel::One) {
            ok = overwrite(file.fd, size, m_level == WipeLevel::Zero ? 0x00 : 0xFF);
            randomPasses = 0;
        } else if (level > 2) {
            ok = overwrite(file.fd, size, 0x00) && (m_stopping || overwrite(file.fd, size, 0xFF));
            randomPasses = level - 2;
        }
        for (int pass = 0; ok && !m_stopping && pass < randomPasses; ++pass)
            ok = overwrite(file.fd, m_level == WipeLevel::Header ? std::min<qint64>(size, kBuffer) : size, -1);
        if (ok && !m_stopping && level > 2) {
            // Masks the size: a random 1 B to 4 KiB x passes (not counted
            // as progress).
            const qint64 masked = 1 + QRandomGenerator::system()->bounded(qint64(4096) * randomPasses);
            ok = ::ftruncate(file.fd, 0) == 0 && overwrite(file.fd, masked, -1, false);
        }
        if (!ok) {
            m_result->failed << tr("%1: %2").arg(path, systemError());
            return true;
        }
        // Stopped part way: what is left is already damaged; it goes, as
        // pea's canceldelete does.
        const QByteArray last = renameAway(dirFd, name, level > 2 && !m_stopping ? randomPasses : 0);
        if (::unlinkat(dirFd, last.constData(), 0) != 0) {
            const int error = errno;
            putBack(dirFd, last, name);
            m_result->failed << tr("%1: %2").arg(path, systemError(error));
        } else {
            ++m_result->files;
        }
        return !m_stopping || stoppedNow();
    }

    // Writes size bytes of fill (-1: random) from the start, in place, and
    // flushes them to the disk (every 64 MiB, and at the end). Stopped, it
    // returns at once: the file goes next.
    bool overwrite(int fd, qint64 size, int fill, bool counted = true)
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
            if (written % (64 * 1024 * 1024) == 0 && ::fdatasync(fd) != 0)
                return false;
            if (counted && !step(piece))
                return true;
        }
        return ::fsync(fd) == 0;
    }

    WipeLevel m_level;
    RawProgress m_progress;
    WipeResult *m_result;
    qint64 m_done = 0;
    qint64 m_total = 0;
    bool m_stopping = false;
    bool m_top = false;
};

// An input made ready: its folder open, its name in it, its file system.
struct Input
{
    QString path;
    std::unique_ptr<Fd> parent;
    QByteArray name;
    dev_t device = 0;
};

// Clean absolute paths, without trailing slashes (so a link given as
// "link/" is the link), "." and ".." refused, each once, and none inside
// another one given.
QStringList cleanInputs(const QStringList &paths, WipeResult *result)
{
    QStringList clean;
    for (const QString &path : paths) {
        QString trimmed = path;
        while (trimmed.size() > 1 && trimmed.endsWith(QLatin1Char('/')))
            trimmed.chop(1);
        const QString last = trimmed.section(QLatin1Char('/'), -1);
        if (last == QStringLiteral(".") || last == QStringLiteral("..") || trimmed == QStringLiteral("/")) {
            result->failed << tr("%1: not deleted (\".\", \"..\" or \"/\")").arg(path);
            continue;
        }
        const QString absolute = QDir::cleanPath(QFileInfo(trimmed).absoluteFilePath());
        if (!clean.contains(absolute))
            clean << absolute;
    }
    QStringList kept;
    for (const QString &path : std::as_const(clean)) {
        const bool inside = std::any_of(clean.cbegin(), clean.cend(), [&path](const QString &other) {
            return path.startsWith(other + QLatin1Char('/'));
        });
        if (!inside)
            kept << path;
    }
    return kept;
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
        for (const QString &path : cleanInputs(paths, &result)) {
            if (progress && !progress(0, 0)) {
                result.stopped = true;
                return result;
            }
            const bool folder = QFileInfo(path).isDir() && !QFileInfo(path).isSymLink();
            QString error;
            if (!core::moveToTrash(path, &error))
                result.failed << tr("%1: cannot be moved to the trash: %2").arg(path, error);
            else if (folder)
                ++result.folders;
            else
                ++result.files;
        }
        return result;
    }
    Wiper wiper(level, progress, &result);
    std::vector<Input> inputs;
    for (const QString &path : cleanInputs(paths, &result)) {
        const QFileInfo info(path);
        Input input;
        input.path = path;
        input.parent = std::make_unique<Fd>(
            ::open(QFile::encodeName(info.absolutePath()).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
        input.name = QFile::encodeName(info.fileName());
        struct stat st {};
        if (input.parent->fd < 0
            || ::fstatat(input.parent->fd, input.name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
            result.failed << tr("%1: %2").arg(path, systemError());
            continue;
        }
        input.device = st.st_dev;
        inputs.push_back(std::move(input));
    }
    qint64 total = 0;
    for (const Input &input : inputs)
        total += wiper.count(input.parent->fd, input.name, input.device);
    wiper.setTotal(total);
    for (const Input &input : inputs) {
        wiper.nextIsInput();
        if (!wiper.remove(input.parent->fd, input.name, input.path, input.device))
            break;
    }
    return result;
}

} // namespace ceazip::pea
