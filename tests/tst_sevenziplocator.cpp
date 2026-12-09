// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/backends/SevenZipLocator
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/SevenZipLocator.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace ceazip::core;

namespace {

QString makeProgram(const QString &dir, const QString &name, bool executable = true)
{
    QDir().mkpath(dir);
    const QString path = QDir(dir).filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        qFatal("cannot create %s", qPrintable(path));
    file.write("#!/bin/sh\n");
    file.close();
    QFile::Permissions perms = QFile::ReadOwner | QFile::WriteOwner;
    if (executable)
        perms |= QFile::ExeOwner;
    file.setPermissions(perms);
    return path;
}

} // namespace

class TestSevenZipLocator : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        // A fresh folder for each test, so programs made by one test are
        // not found by the next.
        m_tmpDir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_tmpDir->isValid());
        m_savedPath = qgetenv("PATH");
        // An empty folder on PATH, so the system's 7-Zip is not found.
        m_emptyBin = tmp(QStringLiteral("empty-bin"));
        QDir().mkpath(m_emptyBin);
        qputenv("PATH", QFile::encodeName(m_emptyBin));
        qunsetenv("CEAZIP_7Z");
    }

    void cleanup()
    {
        qputenv("PATH", m_savedPath);
        qunsetenv("CEAZIP_7Z");
        m_tmpDir.reset();
    }

    void nothingFound()
    {
        QCOMPARE(findSevenZip(tmp(QStringLiteral("app"))), QString());
    }

    void environmentVariableFirst()
    {
        const QString env = makeProgram(tmp(QStringLiteral("env")), "my7z");
        makeProgram(tmp(QStringLiteral("app/7z")), QStringLiteral("7zz"));
        qputenv("CEAZIP_7Z", QFile::encodeName(env));
        QCOMPARE(findSevenZip(tmp(QStringLiteral("app"))), env);
    }

    void environmentVariableNotExecutable()
    {
        const QString env =
            makeProgram(tmp(QStringLiteral("env")), QStringLiteral("my7z"), false);
        const QString bundled =
            makeProgram(tmp(QStringLiteral("app/7z")), QStringLiteral("7zz"));
        qputenv("CEAZIP_7Z", QFile::encodeName(env));
        QCOMPARE(findSevenZip(tmp(QStringLiteral("app"))), bundled);
    }

    void bundledBeforePath()
    {
        const QString bundled =
            makeProgram(tmp(QStringLiteral("app/7z")), QStringLiteral("7z"));
        makeProgram(m_emptyBin, QStringLiteral("7zz"));
        QCOMPARE(findSevenZip(tmp(QStringLiteral("app"))), bundled);
    }

    void onPath_data()
    {
        QTest::addColumn<QStringList>("installed");
        QTest::addColumn<QString>("expected");
        QTest::newRow("7za only") << QStringList{"7za"} << "7za";
        QTest::newRow("7z over 7za") << QStringList{"7za", "7z"} << "7z";
        QTest::newRow("7zz over 7z") << QStringList{"7z", "7zz"} << "7zz";
    }

    void onPath()
    {
        QFETCH(QStringList, installed);
        QFETCH(QString, expected);
        for (const QString &name : installed)
            makeProgram(m_emptyBin, name);
        QCOMPARE(findSevenZip(QString()), QDir(m_emptyBin).filePath(expected));
    }

    void searchLocationsListed()
    {
        qputenv("CEAZIP_7Z", "/opt/x/7z");
        const QStringList locations = sevenZipSearchLocations(QStringLiteral("/app"));
        QCOMPARE(locations.value(0), QStringLiteral("/opt/x/7z"));
        QVERIFY(locations.contains(QStringLiteral("/app/7z/7zz")));
        QVERIFY(locations.contains(QStringLiteral("/app/7z/7z")));
    }

private:
    QString tmp(const QString &name) const { return m_tmpDir->filePath(name); }

    std::unique_ptr<QTemporaryDir> m_tmpDir;
    QByteArray m_savedPath;
    QString m_emptyBin;
};

QTEST_GUILESS_MAIN(TestSevenZipLocator)
#include "tst_sevenziplocator.moc"
