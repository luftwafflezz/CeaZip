// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/PathUtils
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/PathUtils.h"

#include <QTest>

using namespace ceazip::core;

class TestPathUtils : public QObject
{
    Q_OBJECT

private slots:
    void fileName_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("expected");
        QTest::newRow("plain") << "a.txt" << "a.txt";
        QTest::newRow("slash") << "dir/sub/a.txt" << "a.txt";
        QTest::newRow("backslash") << "dir\\sub\\a.txt" << "a.txt";
        QTest::newRow("mixed, backslash last") << "dir/sub\\a.txt" << "a.txt";
        QTest::newRow("mixed, slash last") << "dir\\sub/a.txt" << "a.txt";
        QTest::newRow("trailing separator") << "dir/" << "";
        QTest::newRow("empty") << "" << "";
    }

    void fileName()
    {
        QFETCH(QString, path);
        QFETCH(QString, expected);
        QCOMPARE(archiveFileName(path), expected);
    }

    void extension_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("expected");
        QTest::newRow("simple") << "a.txt" << ".txt";
        QTest::newRow("last dot wins") << "a.tar.gz" << ".gz";
        QTest::newRow("none") << "Makefile" << "";
        QTest::newRow("dot only in folder") << "v1.2/README" << "";
        QTest::newRow("dot only in windows folder") << "v1.2\\README" << "";
        QTest::newRow("hidden file") << "dir/.profile" << ".profile";
        QTest::newRow("trailing dot") << "name." << ".";
    }

    void extension()
    {
        QFETCH(QString, path);
        QFETCH(QString, expected);
        QCOMPARE(archiveFileExtension(path), expected);
    }

    void extractionFolder_data()
    {
        QTest::addColumn<QString>("archive");
        QTest::addColumn<QString>("expected");
        QTest::newRow("7z") << "/home/u/photos.7z" << "photos";
        QTest::newRow("dots in name") << "/home/u/my.files.zip" << "my.files";
        QTest::newRow("tar.gz") << "/home/u/src-1.0.tar.gz" << "src-1.0";
        QTest::newRow("tar.zst") << "src.tar.zst" << "src";
        QTest::newRow("upper-case tar") << "SRC.TAR.XZ" << "SRC";
        QTest::newRow("tgz") << "/home/u/src.tgz" << "src";
        QTest::newRow("first volume") << "/home/u/big.7z.001" << "big";
        QTest::newRow("pea first volume") << "/home/u/data.000001.pea" << "data";
        QTest::newRow("tar volume") << "big.tar.001" << "big";
        // Without an extension the folder would take the archive's own
        // name, which is already used by the archive file.
        QTest::newRow("no extension") << "/home/u/backup" << "backup_extracted";
        QTest::newRow("hidden file") << "/home/u/.config.7z" << ".config";
        QTest::newRow("only extension") << "/home/u/.7z" << ".7z_extracted";
    }

    void extractionFolder()
    {
        QFETCH(QString, archive);
        QFETCH(QString, expected);
        QCOMPARE(extractionFolderName(archive), expected);
    }
};

QTEST_GUILESS_MAIN(TestPathUtils)
#include "tst_pathutils.moc"
