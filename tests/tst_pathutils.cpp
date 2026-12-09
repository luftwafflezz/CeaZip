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
};

QTEST_GUILESS_MAIN(TestPathUtils)
#include "tst_pathutils.moc"
