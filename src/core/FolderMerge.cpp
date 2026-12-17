// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: moving extracted files into place
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "FolderMerge.h"

#include "core/backends/StreamCommand.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <ftw.h>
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

mode_t g_umask = 022;

int dropModes(const char *path, const struct stat *st, int type, struct FTW *)
{
    if (type == FTW_SL || type == FTW_SLN)
        return 0;
    const mode_t wanted = st->st_mode & 0777 & ~g_umask;
    if ((st->st_mode & 07777) != wanted)
        ::chmod(path, wanted);
    return 0;
}

} // namespace

void dropUnsafeModes(const QString &root)
{
    // Read by setting it: there is no other way.
    g_umask = ::umask(022);
    ::umask(g_umask);
    ::nftw(QFile::encodeName(root).constData(), dropModes, 64, FTW_PHYS);
}

} // namespace ceazip::core
