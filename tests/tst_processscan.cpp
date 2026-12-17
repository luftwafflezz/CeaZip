// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/ProcessScan
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/ProcessScan.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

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

private:
    QTemporaryDir m_tmp;
};

QTEST_GUILESS_MAIN(TestProcessScan)
#include "tst_processscan.moc"
