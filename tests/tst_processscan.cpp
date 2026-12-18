// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/ProcessScan
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/ProcessScan.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <dirent.h>
#include <unistd.h>

using namespace ceazip::core;

namespace {

// Ended however the test went.
struct Child
{
    QProcess process;
    ~Child()
    {
        process.kill();
        process.waitForFinished();
    }
    void end()
    {
        process.kill();
        process.waitForFinished();
    }
};

// A file under /proc; empty when it cannot be read.
QByteArray procFile(const QByteArray &path)
{
    QFile file(QString::fromLatin1(path));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A line of such a file: the first starting with key, else empty.
QByteArray procLine(const QByteArray &path, const QByteArray &key)
{
    for (const QByteArray &line : procFile(path).split('\n')) {
        if (line.startsWith(key))
            return line;
    }
    return {};
}

// A running process: its real user, the name in its comm, and its
// program's file name (empty when it cannot be read).
struct Process
{
    qint64 pid = 0;
    qint64 user = -1;
    QByteArray name;
    QByteArray program;
};

QList<Process> processes()
{
    QList<Process> found;
    DIR *proc = ::opendir("/proc");
    if (!proc)
        return found;
    while (const dirent *entry = ::readdir(proc)) {
        Process process;
        bool number = false;
        process.pid = QByteArray(entry->d_name).toLongLong(&number);
        if (!number)
            continue;
        const QByteArray base = "/proc/" + QByteArray::number(process.pid);
        const QByteArray uid = procLine(base + "/status", "Uid:").mid(4).simplified();
        process.user = uid.split(' ').value(0).toLongLong(&number);
        process.name = procFile(base + "/comm").trimmed();
        QByteArray program = QFile::encodeName(QFile::symLinkTarget(QString::fromLatin1(base + "/exe")));
        if (program.endsWith(" (deleted)"))
            program.chop(10);
        process.program = program.mid(program.lastIndexOf('/') + 1);
        if (number && !process.name.isEmpty())
            found << process;
    }
    ::closedir(proc);
    return found;
}

} // namespace

class TestProcessScan : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(m_tmp.isValid()); }

    // Working in the folder, or in one inside it: using it.
    void workingFolder()
    {
        const QString folder = m_tmp.filePath(QStringLiteral("work"));
        QVERIFY(QDir().mkpath(folder + QStringLiteral("/sub")));
        // Named alike, but another folder.
        QVERIFY(QDir().mkpath(folder + QStringLiteral("er")));
        Child inside;
        inside.process.setWorkingDirectory(folder + QStringLiteral("/sub"));
        inside.process.start(QStringLiteral("sleep"), {QStringLiteral("30")});
        QVERIFY(inside.process.waitForStarted(30000));
        Child itself;
        itself.process.setWorkingDirectory(folder);
        itself.process.start(QStringLiteral("sleep"), {QStringLiteral("30")});
        QVERIFY(itself.process.waitForStarted(30000));
        Child beside;
        beside.process.setWorkingDirectory(folder + QStringLiteral("er"));
        beside.process.start(QStringLiteral("sleep"), {QStringLiteral("30")});
        QVERIFY(beside.process.waitForStarted(30000));

        QTRY_VERIFY_WITH_TIMEOUT(pidsUsing(folder).contains(inside.process.processId()), 10000);
        const QList<qint64> users = pidsUsing(folder);
        QVERIFY(users.contains(itself.process.processId()));
        QVERIFY(!users.contains(beside.process.processId()));
        // Not this test itself, working elsewhere.
        QVERIFY(!users.contains(QCoreApplication::applicationPid()));
        inside.end();
        itself.end();
        QVERIFY(pidsUsing(folder).isEmpty());
    }

    // A file in the folder held open: using it, also when the folder is
    // named through a symbolic link.
    void openFile()
    {
        const QString folder = m_tmp.filePath(QStringLiteral("open"));
        QVERIFY(QDir().mkpath(folder + QStringLiteral("/1")));
        const QString file = folder + QStringLiteral("/1/held.txt");
        {
            QFile made(file);
            QVERIFY(made.open(QIODevice::WriteOnly));
        }
        const QString link = m_tmp.filePath(QStringLiteral("link"));
        QVERIFY(QFile::link(folder, link));
        Child holder;
        holder.process.setWorkingDirectory(m_tmp.path());
        holder.process.start(QStringLiteral("sh"), {QStringLiteral("-c"),
                                                    QStringLiteral("exec 3<\"$1\" && echo ready && exec sleep 30"),
                                                    QStringLiteral("sh"), file});
        QVERIFY(holder.process.waitForReadyRead(30000));
        QCOMPARE(holder.process.readAllStandardOutput(), QByteArray("ready\n"));
        const qint64 pid = holder.process.processId();
        QVERIFY(pidsUsing(folder).contains(pid));
        QVERIFY(pidsUsing(link).contains(pid));
        QVERIFY(!pidsUsing(m_tmp.filePath(QStringLiteral("work"))).contains(pid));
        holder.end();
        QVERIFY(!pidsUsing(folder).contains(pid));
    }

    // Several folders at once, /proc read once: each with the processes
    // using it (one may use two), none for one not used or not there.
    void severalFolders()
    {
        const QString one = m_tmp.filePath(QStringLiteral("multi/one"));
        const QString two = m_tmp.filePath(QStringLiteral("multi/two"));
        const QString three = m_tmp.filePath(QStringLiteral("multi/three"));
        const QString gone = m_tmp.filePath(QStringLiteral("multi/gone"));
        for (const QString &folder : {one, two, three})
            QVERIFY(QDir().mkpath(folder));
        const QString file = two + QStringLiteral("/held.txt");
        {
            QFile made(file);
            QVERIFY(made.open(QIODevice::WriteOnly));
        }
        Child worker;
        worker.process.setWorkingDirectory(one);
        worker.process.start(QStringLiteral("sleep"), {QStringLiteral("30")});
        QVERIFY(worker.process.waitForStarted(30000));
        // Working in one, a file in two open.
        Child holder;
        holder.process.setWorkingDirectory(one);
        holder.process.start(QStringLiteral("sh"), {QStringLiteral("-c"),
                                                    QStringLiteral("exec 3<\"$1\" && echo ready && exec sleep 30"),
                                                    QStringLiteral("sh"), file});
        QVERIFY(holder.process.waitForReadyRead(30000));
        QCOMPARE(holder.process.readAllStandardOutput(), QByteArray("ready\n"));
        const qint64 working = worker.process.processId();
        const qint64 holding = holder.process.processId();
        QTRY_VERIFY_WITH_TIMEOUT(pidsUsing(one).contains(working), 10000);
        const QStringList folders{one, two, three, gone};
        const QHash<QString, QList<qint64>> users = pidsUsing(folders);
        QVERIFY(users.value(one).contains(working));
        QVERIFY(users.value(one).contains(holding));
        QVERIFY(!users.value(two).contains(working));
        QVERIFY(users.value(two).contains(holding));
        QVERIFY(!users.contains(three));
        QVERIFY(!users.contains(gone));
        worker.end();
        holder.end();
        QVERIFY(pidsUsing(folders).isEmpty());
    }

    // Another process by its program's name; this one is not another.
    void processNamed()
    {
        const QString sleep = QStandardPaths::findExecutable(QStringLiteral("sleep"));
        QVERIFY(!sleep.isEmpty());
        const QString renamed = m_tmp.filePath(QStringLiteral("czscanfake"));
        QVERIFY(QFile::copy(sleep, renamed));
        QVERIFY(!otherProcessNamed(QStringLiteral("czscanfake")));
        Child other;
        other.process.start(renamed, {QStringLiteral("30")});
        QVERIFY(other.process.waitForStarted(30000));
        QTRY_VERIFY_WITH_TIMEOUT(otherProcessNamed(QStringLiteral("czscanfake")), 10000);
        QVERIFY(!otherProcessNamed(QStringLiteral("czscanfak")));
        other.end();
        QVERIFY(!otherProcessNamed(QStringLiteral("czscanfake")));
        QVERIFY(!otherProcessNamed(QFileInfo(QCoreApplication::applicationFilePath()).fileName()));
    }

    // Review finding: another user's CeaZip counted too, though it shares
    // no folders with this user's. Only the real user's own count.
    void processNamedOfThisUser()
    {
        const QString sleep = QStandardPaths::findExecutable(QStringLiteral("sleep"));
        QVERIFY(!sleep.isEmpty());
        QVERIFY(QDir().mkpath(m_tmp.filePath(QStringLiteral("own"))));
        const QString renamed = m_tmp.filePath(QStringLiteral("own/ceazip"));
        QVERIFY(QFile::copy(sleep, renamed));
        Child own;
        own.process.start(renamed, {QStringLiteral("30")});
        QVERIFY(own.process.waitForStarted(30000));
        QTRY_VERIFY_WITH_TIMEOUT(otherProcessNamed(QStringLiteral("ceazip")), 10000);
        QVERIFY(otherProcessNamed(QStringLiteral("ceazip"), ::getuid()));
        // Nor for a user no process has (the highest id but -1).
        QVERIFY(!otherProcessNamed(QStringLiteral("ceazip"), uid_t(-2)));
        own.end();

        // A process of another user (root's, mostly), by a name none of
        // this user's has: not counted, but for that user. One that has
        // ended meanwhile is passed over.
        const qint64 me = ::getuid();
        const QList<Process> all = processes();
        QSet<QByteArray> mine;
        for (const Process &process : all) {
            if (process.user == me)
                mine << process.name << process.program;
        }
        bool checked = false;
        for (const Process &process : all) {
            if (process.user == me || mine.contains(process.name))
                continue;
            const QString name = QString::fromLocal8Bit(process.name);
            const bool counted = otherProcessNamed(name);
            const bool countedForThem = otherProcessNamed(name, uid_t(process.user));
            if (!QFileInfo::exists(QStringLiteral("/proc/%1").arg(process.pid)))
                continue;
            QVERIFY2(!counted, process.name.constData());
            QVERIFY2(countedForThem, process.name.constData());
            checked = true;
            break;
        }
        if (!checked)
            qInfo("No process of another user to check.");
    }

    // Review finding: a program run from the folder, working elsewhere and
    // holding nothing in it open, was not counted. Also once removed, and
    // with spaces in the path.
    void programInFolder()
    {
        const QString sleep = QStandardPaths::findExecutable(QStringLiteral("sleep"));
        QVERIFY(!sleep.isEmpty());
        const QString folder = m_tmp.filePath(QStringLiteral("prog dir"));
        QVERIFY(QDir().mkpath(folder + QStringLiteral("/bin x")));
        const QString program = folder + QStringLiteral("/bin x/sl eep");
        QVERIFY(QFile::copy(sleep, program));
        Child runner;
        runner.process.setWorkingDirectory(m_tmp.path());
        runner.process.start(program, {QStringLiteral("30")});
        QVERIFY(runner.process.waitForStarted(30000));
        const qint64 pid = runner.process.processId();
        QTRY_VERIFY_WITH_TIMEOUT(pidsUsing(folder).contains(pid), 10000);
        QVERIFY(pidsUsing(folder + QStringLiteral("/bin x")).contains(pid));
        QVERIFY(!pidsUsing(m_tmp.filePath(QStringLiteral("work"))).contains(pid));
        // "<path> (deleted)" now.
        QVERIFY(QFile::remove(program));
        QVERIFY(pidsUsing(folder).contains(pid));
        runner.end();
        QVERIFY(!pidsUsing(folder).contains(pid));
    }

    // A program removed, and a folder made where it was: not in that
    // folder, but still in the one it was in.
    void removedProgramIsNotTheFolder()
    {
        const QString sleep = QStandardPaths::findExecutable(QStringLiteral("sleep"));
        QVERIFY(!sleep.isEmpty());
        const QString folder = m_tmp.filePath(QStringLiteral("removed"));
        const QString path = folder + QStringLiteral("/was a file");
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(QFile::copy(sleep, path));
        Child runner;
        runner.process.setWorkingDirectory(QDir::rootPath());
        runner.process.start(path, {QStringLiteral("30")});
        QVERIFY(runner.process.waitForStarted(30000));
        const qint64 pid = runner.process.processId();
        QTRY_VERIFY_WITH_TIMEOUT(pidsUsing(folder).contains(pid), 10000);
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkpath(path));
        QVERIFY(!pidsUsing(path).contains(pid));
        QVERIFY(pidsUsing(folder).contains(pid));
    }

    // Review finding: a library loaded from the folder (mapped, its file
    // closed) by a program from elsewhere was not counted.
    void libraryInFolder()
    {
        // The C library this test runs with, copied into the folder and
        // loaded from there by a system program.
        QByteArray libc;
        {
            QFile maps(QStringLiteral("/proc/self/maps"));
            QVERIFY(maps.open(QIODevice::ReadOnly));
            for (const QByteArray &line : maps.readAll().split('\n')) {
                const qsizetype at = line.indexOf('/');
                if (at >= 0 && line.endsWith("/libc.so.6"))
                    libc = line.mid(at);
            }
        }
        if (libc.isEmpty())
            QSKIP("No libc.so.6 mapped here.");
        const QString sleep = QStandardPaths::findExecutable(QStringLiteral("sleep"));
        QVERIFY(!sleep.isEmpty());
        const QString folder = m_tmp.filePath(QStringLiteral("lib dir"));
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(QFile::copy(QFile::decodeName(libc), folder + QStringLiteral("/libc.so.6")));
        Child runner;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("LD_LIBRARY_PATH"), folder);
        environment.remove(QStringLiteral("LD_PRELOAD"));
        runner.process.setProcessEnvironment(environment);
        runner.process.setWorkingDirectory(m_tmp.path());
        runner.process.start(sleep, {QStringLiteral("30")});
        QVERIFY(runner.process.waitForStarted(30000));
        const qint64 pid = runner.process.processId();
        // Loaded from there (the loader maps it before sleep starts).
        const QByteArray maps = "/proc/" + QByteArray::number(pid) + "/maps";
        QTRY_VERIFY_WITH_TIMEOUT(procFile(maps).contains(QFile::encodeName(folder) + "/libc.so.6"), 10000);
        QVERIFY(pidsUsing(folder).contains(pid));
        QVERIFY(!pidsUsing(m_tmp.filePath(QStringLiteral("work"))).contains(pid));
        runner.end();
        QVERIFY(!pidsUsing(folder).contains(pid));
    }

private:
    QTemporaryDir m_tmp;
};

QTEST_GUILESS_MAIN(TestProcessScan)
#include "tst_processscan.moc"
