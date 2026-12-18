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

// path is in folder.
bool inside(const QByteArray &path, const QByteArray &folder)
{
    return path.startsWith(folder) && path.size() > folder.size() && path.at(folder.size()) == '/';
}

// path is folder, or in it.
bool inFolder(const QByteArray &path, const QByteArray &folder)
{
    return path == folder || inside(path, folder);
}

// The file at path (a program or a mapped file, never a folder) is in
// folder: also when removed since, which the kernel writes "<path>
// (deleted)" (a file once where folder is now is not in it).
bool fileInFolder(QByteArray path, const QByteArray &folder)
{
    if (path.endsWith(" (deleted)"))
        path.chop(10);
    return inside(path, folder);
}

// A file in folder is mapped by the process at base (/proc/<pid>): the
// path that ends each line of its maps, after five fields, may have
// spaces in it.
bool mapsFrom(const QByteArray &base, const QByteArray &folder)
{
    QFile maps(QString::fromLatin1(base + "/maps"));
    if (!maps.open(QIODevice::ReadOnly))
        return false;
    // Read whole: the file is made as it is read.
    const QByteArray all = maps.readAll();
    if (!all.contains(folder))
        return false;
    for (const QByteArray &line : all.split('\n')) {
        qsizetype at = 0;
        for (int field = 0; field < 5; ++field) {
            while (at < line.size() && line.at(at) != ' ')
                ++at;
            while (at < line.size() && line.at(at) == ' ')
                ++at;
        }
        if (at < line.size() && line.at(at) == '/' && fileInFolder(line.mid(at), folder))
            return true;
    }
    return false;
}

// The real user of the process at base (/proc/<pid>), from its status;
// -1 when that cannot be read.
qint64 realUser(const QByteArray &base)
{
    QFile status(QString::fromLatin1(base + "/status"));
    if (!status.open(QIODevice::ReadOnly))
        return -1;
    for (const QByteArray &line : status.readAll().split('\n')) {
        // "Uid:" then the real, effective, saved and file system ids.
        if (line.startsWith("Uid:")) {
            bool number = false;
            const qint64 user = line.mid(4).simplified().split(' ').value(0).toLongLong(&number);
            return number ? user : -1;
        }
    }
    return -1;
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
        if (inFolder(linkTarget(base + "/cwd"), wanted) || fileInFolder(linkTarget(base + "/exe"), wanted)) {
            users << pid;
            continue;
        }
        const QByteArray fds = base + "/fd";
        bool holds = false;
        if (DIR *held = ::opendir(fds.constData())) {
            while (const dirent *entry = ::readdir(held)) {
                if (entry->d_name[0] == '.')
                    continue;
                if (inFolder(linkTarget(fds + '/' + entry->d_name), wanted)) {
                    holds = true;
                    break;
                }
            }
            ::closedir(held);
        }
        if (holds || mapsFrom(base, wanted))
            users << pid;
    }
    return users;
}

bool otherProcessNamed(const QString &name)
{
    return otherProcessNamed(name, ::getuid());
}

bool otherProcessNamed(const QString &name, uid_t user)
{
    const QByteArray wanted = QFile::encodeName(name);
    for (const qint64 pid : otherPids()) {
        const QByteArray base = "/proc/" + QByteArray::number(pid);
        bool named = false;
        QFile comm(QString::fromLatin1(base + "/comm"));
        if (comm.open(QIODevice::ReadOnly)) {
            QByteArray called = comm.readAll();
            if (called.endsWith('\n'))
                called.chop(1);
            named = called == wanted;
        }
        // A program removed since it started reads "<path> (deleted)".
        if (!named) {
            QByteArray program = linkTarget(base + "/exe");
            if (program.endsWith(" (deleted)"))
                program.chop(10);
            named = !program.isEmpty() && program.mid(program.lastIndexOf('/') + 1) == wanted;
        }
        // Another user's is not one this user's CeaZip shares folders with.
        if (named && realUser(base) == qint64(user))
            return true;
    }
    return false;
}

} // namespace ceazip::core
