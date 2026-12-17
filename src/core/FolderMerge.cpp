// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: moving extracted files into place
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "FolderMerge.h"

#include "core/backends/StreamCommand.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

namespace ceazip::core {

namespace {

bool taken(const QString &path)
{
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

bool removeAny(const QString &path)
{
    const QFileInfo info(path);
    if (info.isDir() && !info.isSymLink())
        return QDir(path).removeRecursively();
    return QFile::remove(path);
}

void merge(const QString &from, const QString &to, OverwritePolicy policy, QStringList *failed)
{
    const QFileInfoList items = QDir(from).entryInfoList(
        QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &item : items) {
        const QString source = item.filePath();
        QString target = QDir(to).filePath(item.fileName());
        const bool sourceIsFolder = item.isDir() && !item.isSymLink();
        if (taken(target)) {
            const bool targetIsFolder = QFileInfo(target).isDir();
            if (sourceIsFolder && targetIsFolder) {
                merge(source, target, policy, failed);
                QDir().rmdir(source);
                continue;
            }
            // As 7-Zip -aoa: a file does not replace a folder, nor a folder
            // a file.
            if (policy == OverwritePolicy::Overwrite && sourceIsFolder != targetIsFolder) {
                *failed << target;
                continue;
            }
            bool cleared = true;
            switch (policy) {
            case OverwritePolicy::Skip:
                removeAny(source);
                continue;
            case OverwritePolicy::RenameExtracted:
                target = freeNumberedPath(target, taken);
                break;
            case OverwritePolicy::RenameExisting:
                cleared = QFile::rename(target, freeNumberedPath(target, taken));
                break;
            case OverwritePolicy::Overwrite:
                cleared = removeAny(target);
                break;
            }
            if (!cleared) {
                *failed << target;
                continue;
            }
        }
        if (!QFile::rename(source, target))
            *failed << target;
    }
}

} // namespace

QStringList mergeInto(const QString &from, const QString &to, OverwritePolicy policy)
{
    QStringList failed;
    if (!taken(to)) {
        // Nothing there yet: the whole folder moves at once.
        if (QDir().mkpath(QFileInfo(to).absolutePath()) && QFile::rename(from, to))
            return failed;
    }
    if (!QFileInfo(to).isDir()) {
        failed << to;
        return failed;
    }
    merge(from, to, policy, &failed);
    // Left over: names Qt cannot list (not UTF-8), or what could not be
    // moved. Kept, and reported.
    if (!QDir().rmdir(from) && failed.isEmpty())
        failed << from;
    return failed;
}

namespace {

// Each item under the folder dirFd (not following links): files to their
// permission bits under the umask; folders too, and readable, writable
// and enterable by their owner first, so what they hold is reached.
void dropModesIn(int dirFd, mode_t mask, int depth)
{
    if (depth > 4096)
        return;
    DIR *dir = ::fdopendir(dirFd);
    if (!dir) {
        ::close(dirFd);
        return;
    }
    QList<QByteArray> folders;
    while (const struct dirent *entry = ::readdir(dir)) {
        const QByteArray name(entry->d_name);
        if (name == "." || name == "..")
            continue;
        struct stat st{};
        if (::fstatat(::dirfd(dir), name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0 || S_ISLNK(st.st_mode))
            continue;
        mode_t wanted = st.st_mode & 0777 & ~mask;
        if (S_ISDIR(st.st_mode)) {
            wanted |= S_IRWXU;
            folders << name;
        }
        // One that cannot be changed is left: it is the user's own file.
        if ((st.st_mode & 07777) != wanted && ::fchmodat(::dirfd(dir), name.constData(), wanted, 0) != 0)
            continue;
    }
    for (const QByteArray &name : folders) {
        const int fd = ::openat(::dirfd(dir), name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd >= 0)
            dropModesIn(fd, mask, depth + 1);
    }
    ::closedir(dir);
}

} // namespace

QString liftSingleFolder(const QString &folder)
{
    const QFileInfoList inside =
        QDir(folder).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    if (inside.size() != 1 || !inside.first().isDir() || inside.first().isSymLink())
        return folder;
    auto taken = [](const QString &path) { return QFileInfo::exists(path) || QFileInfo(path).isSymLink(); };
    const QString name = inside.first().fileName();
    const QFileInfo outer(folder);
    const QString parent = outer.absolutePath();
    const QString lifted = QDir(parent).filePath(name);
    QDir dir;
    if (name == outer.fileName()) {
        // Through a free name beside: the two have the same.
        const QString aside = freeNumberedPath(QDir(parent).filePath(QLatin1Char('.') + name + QStringLiteral(".lift")), taken);
        if (!dir.rename(folder, aside))
            return folder;
        if (!dir.rename(QDir(aside).filePath(name), folder)) {
            dir.rename(aside, folder);
            return folder;
        }
        dir.rmdir(aside);
        return folder;
    }
    if (taken(lifted) || !dir.rename(inside.first().absoluteFilePath(), lifted))
        return folder;
    dir.rmdir(folder);
    return lifted;
}

void dropUnsafeModes(const QString &root)
{
    // Read by setting it: there is no other way.
    const mode_t mask = ::umask(022);
    ::umask(mask);
    const int fd = ::open(QFile::encodeName(root).constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd >= 0)
        dropModesIn(fd, mask, 0);
}

} // namespace ceazip::core
