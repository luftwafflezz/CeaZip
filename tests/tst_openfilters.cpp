// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the Open dialog's file filters
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/MainWindow.h"

#include <QTest>

using namespace ceazip;

class TestOpenFilters : public QObject
{
    Q_OBJECT

private slots:
    void archivesFirstThenAllFiles()
    {
        const QStringList filters = app::openArchiveFilters();
        QCOMPARE(filters.size(), 2);
        // The first filter is the one the dialog starts with.
        const QString archives = filters.at(0);
        QVERIFY2(archives.startsWith(QStringLiteral("Archives (*.7z ")), qPrintable(archives.left(40)));
        QVERIFY(archives.endsWith(QLatin1Char(')')));
        const QStringList patterns =
            archives.sliced(archives.indexOf(QLatin1Char('(')) + 1).chopped(1).split(QLatin1Char(' '));
        QVERIFY(patterns.contains(QStringLiteral("*.zip")));
        QVERIFY(patterns.contains(QStringLiteral("*.iso")));
        QVERIFY(patterns.contains(QStringLiteral("*.rar.00")));
        QVERIFY(!patterns.contains(QStringLiteral("*.docx")));
        QVERIFY(!patterns.contains(QString()));
        QCOMPARE(filters.at(1), QStringLiteral("All files (*)"));
    }
};

QTEST_MAIN(TestOpenFilters)
#include "tst_openfilters.moc"
