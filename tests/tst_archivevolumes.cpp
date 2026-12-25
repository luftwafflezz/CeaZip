// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the files a split archive is made of
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/ArchiveVolumes.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip;

class TestArchiveVolumes : public QObject
{
    Q_OBJECT

private slots:
    void volumes_data()
    {
        QTest::addColumn<QStringList>("onDisk");
        QTest::addColumn<QString>("given");
        QTest::addColumn<QStringList>("expected");

        const QStringList seven{"a.7z.001", "a.7z.002", "a.7z.003"};
        QTest::newRow("whole") << QStringList{"a.zip", "b.z01"} << "a.zip" << QStringList{"a.zip"};
        QTest::newRow("numbered") << seven + QStringList{"b.7z.004"} << "a.7z.001" << seven;
        QTest::newRow("numbered, from a later one") << seven << "a.7z.003" << seven;
        QTest::newRow("numbered, one missing") << QStringList{"a.7z.001", "a.7z.003"} << "a.7z.001"
                                               << QStringList{"a.7z.001"};
        QTest::newRow("numbered, first missing") << QStringList{"a.7z.002", "a.7z.003"} << "a.7z.002"
                                                 << QStringList{"a.7z.002"};
        QTest::newRow("rar parts") << QStringList{"a.part01.rar", "a.part02.rar"} << "a.part02.rar"
                                   << QStringList{"a.part01.rar", "a.part02.rar"};
        QTest::newRow("old rar") << QStringList{"a.rar", "a.r00", "a.r01"} << "a.rar"
                                 << QStringList{"a.rar", "a.r00", "a.r01"};
        QTest::newRow("old rar, from a later one") << QStringList{"a.RAR", "a.R00"} << "a.R00"
                                                   << QStringList{"a.RAR", "a.R00"};
        QTest::newRow("zip") << QStringList{"a.zip", "a.z01", "a.z02"} << "a.z02"
                             << QStringList{"a.zip", "a.z01", "a.z02"};
        QTest::newRow("pea") << QStringList{"a.000001.pea", "a.000002.pea"} << "a.000001.pea"
                             << QStringList{"a.000001.pea", "a.000002.pea"};
        QTest::newRow("not there") << QStringList{} << "a.7z.001" << QStringList{"a.7z.001"};
        QTest::newRow("a year") << QStringList{"notes.2026"} << "notes.2026" << QStringList{"notes.2026"};
    }

    void volumes()
    {
        QFETCH(QStringList, onDisk);
        QFETCH(QString, given);
        QFETCH(QStringList, expected);
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        for (const QString &name : onDisk) {
            QFile file(folder.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        QStringList paths;
        for (const QString &name : expected)
            paths << folder.filePath(name);
        QCOMPARE(core::archiveVolumes(folder.filePath(given)), paths);
    }

    // .r99 is followed by .s00.
    void manyOldRarVolumes()
    {
        QTemporaryDir folder;
        QStringList names{QStringLiteral("a.rar")};
        for (int n = 0; n < 102; ++n)
            names << QStringLiteral("a.%1%2").arg(QLatin1Char(n < 100 ? 'r' : 's')).arg(n % 100, 2, 10, QLatin1Char('0'));
        for (const QString &name : names) {
            QFile file(folder.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        const QStringList found = core::archiveVolumes(folder.filePath(QStringLiteral("a.s01")));
        QCOMPARE(found.size(), names.size());
        QCOMPARE(found.last(), folder.filePath(QStringLiteral("a.s01")));
    }
};

QTEST_GUILESS_MAIN(TestArchiveVolumes)
#include "tst_archivevolumes.moc"
