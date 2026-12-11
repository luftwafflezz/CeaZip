// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/NameEdits
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/NameEdits.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <cerrno>
#include <unistd.h>

using namespace ceazip::core;

class TestNameEdits : public QObject
{
    Q_OBJECT

private slots:
    // checkfilename: errs on the safe side, for other systems too.
    void validNames_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("valid");
        QTest::newRow("plain") << "a b.txt" << true;
        QTest::newRow("unicode") << "été.zip" << true;
        QTest::newRow("colon") << "a:b" << true; // Allowed on Linux.
        QTest::newRow("empty") << "" << false;
        QTest::newRow("dot") << "." << false;
        QTest::newRow("dotdot") << ".." << false;
        QTest::newRow("slash") << "a/b" << false;
        QTest::newRow("backslash") << "a\\b" << false;
        QTest::newRow("star") << "a*" << false;
        QTest::newRow("question") << "a?" << false;
        QTest::newRow("less") << "a<" << false;
        QTest::newRow("greater") << "a>" << false;
        QTest::newRow("pipe") << "a|b" << false;
        QTest::newRow("control") << QStringLiteral("a\tb") << false;
        QTest::newRow("newline") << QStringLiteral("a\nb") << false;
        QTest::newRow("seven spaces") << "a       b" << false;
        QTest::newRow("six spaces") << "a      b" << true;
        QTest::newRow("one quote") << "it's" << true;
        QTest::newRow("both quotes") << "it's \"x\"" << false; // Cannot be quoted for a shell.
    }

    void validNames()
    {
        QFETCH(QString, name);
        QFETCH(bool, valid);
        QCOMPARE(isValidFileName(name), valid);
    }

    // cutextension: only what looks like an extension (up to 6
    // characters with its dot, no space).
    void extensions_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("base");
        QTest::addColumn<QString>("extension");
        QTest::newRow("txt") << "a.txt" << "a" << ".txt";
        QTest::newRow("double") << "a.tar.gz" << "a.tar" << ".gz";
        QTest::newRow("long") << "notes.config" << "notes.config" << "";
        QTest::newRow("six") << "x.jpeg2" << "x" << ".jpeg2";
        QTest::newRow("space") << "v1. final" << "v1. final" << "";
        QTest::newRow("none") << "README" << "README" << "";
        QTest::newRow("hidden") << ".bashrc" << ".bashrc" << ""; // Not an extension (FPC: all of it).
        QTest::newRow("hidden ext") << ".bashrc.bak" << ".bashrc" << ".bak";
    }

    void extensions()
    {
        QFETCH(QString, name);
        QFETCH(QString, base);
        QFETCH(QString, extension);
        QCOMPARE(splitExtension(name), std::make_pair(base, extension));
    }

    // apply_timestamptofilename: four styles; folders keep their whole
    // name; a path before the name stays.
    void timestamps()
    {
        const QDateTime now(QDate(2026, 3, 4), QTime(5, 6, 7));
        QCOMPARE(withTimestamp(QStringLiteral("a.txt"), false, TimestampStyle::AfterWithTime, now),
                 QStringLiteral("a.20260304.050607.txt"));
        QCOMPARE(withTimestamp(QStringLiteral("a.txt"), false, TimestampStyle::After, now), QStringLiteral("a.20260304.txt"));
        QCOMPARE(withTimestamp(QStringLiteral("a.txt"), false, TimestampStyle::BeforeWithTime, now),
                 QStringLiteral("20260304.050607.a.txt"));
        QCOMPARE(withTimestamp(QStringLiteral("a.txt"), false, TimestampStyle::Before, now), QStringLiteral("20260304.a.txt"));
        QCOMPARE(withTimestamp(QStringLiteral("dir.v2"), true, TimestampStyle::After, now), QStringLiteral("dir.v2.20260304"));
        QCOMPARE(withTimestamp(QStringLiteral("sub/a.txt"), false, TimestampStyle::After, now),
                 QStringLiteral("sub/a.20260304.txt"));
    }

    // apply_dirnametoname: "folder - name" or "name - folder", the
    // folder's name cut to 128 characters; not at the root.
    void folderNames()
    {
        QCOMPARE(withFolderName(QStringLiteral("a.txt"), false, QStringLiteral("/home/u/Photos"), true),
                 QStringLiteral("Photos - a.txt"));
        QCOMPARE(withFolderName(QStringLiteral("a.txt"), false, QStringLiteral("/home/u/Photos/"), false),
                 QStringLiteral("a - Photos.txt"));
        QCOMPARE(withFolderName(QStringLiteral("dir.v2"), true, QStringLiteral("/home/u/Photos"), false),
                 QStringLiteral("dir.v2 - Photos"));
        QCOMPARE(withFolderName(QStringLiteral("a.txt"), false, QStringLiteral("/"), true), QStringLiteral("a.txt"));
        QCOMPARE(withFolderName(QStringLiteral("a.txt"), false, QStringLiteral("/ab"), true), QStringLiteral("ab - a.txt"));
        const QString longName(200, QLatin1Char('x'));
        QCOMPARE(withFolderName(QStringLiteral("a"), false, QStringLiteral("/h/") + longName, true),
                 QString(128, QLatin1Char('x')) + QStringLiteral(" - a"));
    }

    // Never over an existing file or folder, even one made meanwhile.
    void renameNeverReplaces()
    {
        QTemporaryDir dir;
        const QString a = dir.filePath(QStringLiteral("a")), b = dir.filePath(QStringLiteral("b"));
        QFile fa(a), fb(b);
        QVERIFY(fa.open(QIODevice::WriteOnly) && fa.write("a") == 1);
        fa.close();
        QVERIFY(fb.open(QIODevice::WriteOnly) && fb.write("b") == 1);
        fb.close();
        QCOMPARE(renameWithoutReplacing(a, b), RenameResult::Exists);
        QVERIFY(fb.open(QIODevice::ReadOnly));
        QCOMPARE(fb.readAll(), QByteArray("b"));
        fb.close();
        QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("d")));
        QCOMPARE(renameWithoutReplacing(a, dir.filePath(QStringLiteral("d"))), RenameResult::Exists);
        QCOMPARE(renameWithoutReplacing(a, dir.filePath(QStringLiteral("c"))), RenameResult::Done);
        QVERIFY(!QFile::exists(a));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("c"))));
        QCOMPARE(renameWithoutReplacing(a, dir.filePath(QStringLiteral("e"))), RenameResult::Failed);
        // Another name for the same file (a hard link) is taken too: the
        // check for a case change on case-insensitive disks must not
        // mistake it for one (rename(2) would do nothing and succeed).
        const QString upper = dir.filePath(QStringLiteral("C"));
        QVERIFY(::link(QFile::encodeName(dir.filePath(QStringLiteral("c"))).constData(),
                       QFile::encodeName(upper).constData())
                == 0);
        QCOMPARE(renameWithoutReplacing(dir.filePath(QStringLiteral("c")), upper), RenameResult::Exists);
        QVERIFY(QDir(dir.path()).entryList().contains(QStringLiteral("c")));
        QVERIFY(QDir(dir.path()).entryList().contains(QStringLiteral("C")));
        // Why a rename failed.
        int error = 0;
        QCOMPARE(renameWithoutReplacing(dir.filePath(QStringLiteral("gone")), dir.filePath(QStringLiteral("g")), &error),
                 RenameResult::Failed);
        QCOMPARE(error, ENOENT);
        // Folders too.
        QCOMPARE(renameWithoutReplacing(dir.filePath(QStringLiteral("d")), dir.filePath(QStringLiteral("f"))),
                 RenameResult::Done);
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("f"))).isDir());
    }
};

QTEST_GUILESS_MAIN(TestNameEdits)
#include "tst_nameedits.moc"
