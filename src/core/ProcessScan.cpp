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

// A file in folder is mapped by the process whose maps are all: the path
// that ends each line, after five fields, may have spaces in it.
bool mapsFrom(const QByteArray &all, const QByteArray &folder)
{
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
    return pidsUsing(QStringList{folder}).value(folder);
}

QHash<QString, QList<qint64>> pidsUsing(const QStringList &folders)
{
    QHash<QString, QList<qint64>> users;
    // Each folder there, and its canonical path, encoded.
    QList<std::pair<QString, QByteArray>> wanted;
    for (const QString &folder : folders) {
        const QString canonical = QFileInfo(folder).canonicalFilePath();
        if (!canonical.isEmpty())
            wanted.append({folder, QFile::encodeName(canonical)});
    }
    if (wanted.isEmpty())
        return users;
    for (const qint64 pid : otherPids()) {
        const QByteArray base = "/proc/" + QByteArray::number(pid);
        // Those of wanted this process uses, found so far.
        QList<bool> found(wanted.size(), false);
        qsizetype left = wanted.size();
        auto mark = [&wanted, &found, &left](auto uses) {
            for (qsizetype i = 0; i < wanted.size(); ++i) {
                if (!found.at(i) && uses(wanted.at(i).second)) {
                    found[i] = true;
                    --left;
                }
            }
        };
        const QByteArray cwd = linkTarget(base + "/cwd");
        const QByteArray exe = linkTarget(base + "/exe");
        mark([&cwd, &exe](const QByteArray &folder) { return inFolder(cwd, folder) || fileInFolder(exe, folder); });
        const QByteArray fds = base + "/fd";
        if (left > 0) {
            if (DIR *held = ::opendir(fds.constData())) {
                while (left > 0) {
                    const dirent *entry = ::readdir(held);
                    if (!entry)
                        break;
                    if (entry->d_name[0] == '.')
                        continue;
                    const QByteArray target = linkTarget(fds + '/' + entry->d_name);
                    mark([&target](const QByteArray &folder) { return inFolder(target, folder); });
                }
                ::closedir(held);
            }
        }
        if (left > 0) {
            QFile maps(QString::fromLatin1(base + "/maps"));
            // Read whole: the file is made as it is read.
            const QByteArray all = maps.open(QIODevice::ReadOnly) ? maps.readAll() : QByteArray();
            mark([&all](const QByteArray &folder) { return mapsFrom(all, folder); });
        }
        for (qsizetype i = 0; i < wanted.size(); ++i) {
            if (found.at(i))
                users[wanted.at(i).first] << pid;
        }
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
