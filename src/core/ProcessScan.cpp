// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: running processes using a folder, read from /proc
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/ProcessScan.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>

#include <dirent.h>
#include <limits.h>
#include <unistd.h>

namespace ceazip::core {

namespace {

// The process ids under /proc, this process's left out.
QList<qint64> otherPids()
{
    QList<qint64> pids;
    DIR *proc = ::opendir("/proc");
    if (!proc)
        return pids;
    const qint64 own = QCoreApplication::applicationPid();
    while (const dirent *entry = ::readdir(proc)) {
        bool number = false;
        const qint64 pid = QByteArray(entry->d_name).toLongLong(&number);
        if (number && pid > 0 && pid != own)
            pids << pid;
    }
    ::closedir(proc);
    return pids;
}

// Where the symbolic link at path leads; empty when it cannot be read.
QByteArray linkTarget(const QByteArray &path)
{
    char target[PATH_MAX];
    const ssize_t size = ::readlink(path.constData(), target, sizeof target);
    if (size <= 0)
        return {};
    return QByteArray(target, size);
}

// path is folder, or in it.
bool inFolder(const QByteArray &path, const QByteArray &folder)
{
    return path == folder || (path.startsWith(folder) && path.size() > folder.size() && path.at(folder.size()) == '/');
}

} // namespace

QList<qint64> pidsUsing(const QString &folder)
{
    QList<qint64> users;
    const QString canonical = QFileInfo(folder).canonicalFilePath();
    if (canonical.isEmpty())
        return users;
    const QByteArray wanted = QFile::encodeName(canonical);
    for (const qint64 pid : otherPids()) {
        const QByteArray base = "/proc/" + QByteArray::number(pid);
        if (inFolder(linkTarget(base + "/cwd"), wanted)) {
            users << pid;
            continue;
        }
        const QByteArray fds = base + "/fd";
        DIR *held = ::opendir(fds.constData());
        if (!held)
            continue;
        while (const dirent *entry = ::readdir(held)) {
            if (entry->d_name[0] == '.')
                continue;
            if (inFolder(linkTarget(fds + '/' + entry->d_name), wanted)) {
                users << pid;
                break;
            }
        }
        ::closedir(held);
    }
    return users;
}

bool otherProcessNamed(const QString &name)
{
    const QByteArray wanted = QFile::encodeName(name);
    for (const qint64 pid : otherPids()) {
        const QByteArray base = "/proc/" + QByteArray::number(pid);
        QFile comm(QString::fromLatin1(base + "/comm"));
        if (comm.open(QIODevice::ReadOnly)) {
            QByteArray called = comm.readAll();
            if (called.endsWith('\n'))
                called.chop(1);
            if (called == wanted)
                return true;
        }
        // A program removed since it started reads "<path> (deleted)".
        QByteArray program = linkTarget(base + "/exe");
        if (program.endsWith(" (deleted)"))
            program.chop(10);
        if (!program.isEmpty() && program.mid(program.lastIndexOf('/') + 1) == wanted)
            return true;
    }
    return false;
}

} // namespace ceazip::core
