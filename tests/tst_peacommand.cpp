// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for ceazip-pea's split and join command lines
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/PeaCommand.h"

#include <QSet>
#include <QTest>

using namespace ceazip::core;

class TestPeaCommand : public QObject
{
    Q_OBJECT

private slots:
    void splitArguments()
    {
        QCOMPARE(peaSplitArguments(QStringLiteral("/d/a.iso"), QStringLiteral("/d/a.iso"), 1457664,
                                   QStringLiteral("CRC32")),
                 (QStringList{"RFS", "/d/a.iso", "1457664", "CRC32", "BATCH", "/d/a.iso"}));
    }

    void joinArguments()
    {
        QCOMPARE(peaJoinArguments(QStringLiteral("/d/a.iso.001"), QStringLiteral("/d/a - 1.iso")),
                 (QStringList{"RFJ", "/d/a.iso.001", "BATCH", "/d/a - 1.iso"}));
    }

    void splitBaseIsFree_data()
    {
        QTest::addColumn<QStringList>("taken");
        QTest::addColumn<QString>("base");
        QTest::newRow("free") << QStringList{"/d/a.iso"} << "/d/a.iso";
        QTest::newRow("volume taken") << QStringList{"/d/a.iso", "/d/a.iso.001"} << "/d/a - 1.iso";
        QTest::newRow("check taken") << QStringList{"/d/a.iso.check", "/d/a - 1.iso.002"} << "/d/a - 2.iso";
        QTest::newRow("no extension") << QStringList{"/d/a.001"} << "/d/a - 1";
    }

    void splitBaseIsFree()
    {
        QFETCH(QStringList, taken);
        QFETCH(QString, base);
        const QSet<QString> files(taken.cbegin(), taken.cend());
        // Volumes are checked up to the count the split makes.
        QCOMPARE(freeSplitBase(QStringLiteral("/d/a") + (base.endsWith(QStringLiteral("iso")) ? ".iso" : ""), 3,
                               [&](const QString &path) { return files.contains(path); }),
                 base);
    }

    void joinOutputIsFree_data()
    {
        QTest::addColumn<QStringList>("taken");
        QTest::addColumn<QString>("output");
        QTest::newRow("free") << QStringList{} << "/d/a.iso";
        QTest::newRow("taken") << QStringList{"/d/a.iso", "/d/a - 1.iso"} << "/d/a - 2.iso";
    }

    void joinOutputIsFree()
    {
        QFETCH(QStringList, taken);
        QFETCH(QString, output);
        const QSet<QString> files(taken.cbegin(), taken.cend());
        QCOMPARE(joinOutput(QStringLiteral("/d/a.iso.001"), [&](const QString &path) { return files.contains(path); }),
                 output);
    }

    void checkArguments()
    {
        // PeaZip's "common algorithms".
        QCOMPARE(peaCheckArguments({QStringLiteral("/d/a"), QStringLiteral("/d/b")}),
                 (QStringList{"CHECK", "HEX", "CRC32", "CRC64", "MD5", "RIPEMD160", "SHA1", "BLAKE2S", "SHA256",
                              "SHA3_256", "ON", "/d/a", "/d/b"}));
    }

    void compareArguments()
    {
        QCOMPARE(peaCompareArguments(QStringLiteral("/d/a"), QStringLiteral("/d/b")),
                 (QStringList{"COMPARE", "/d/a", "/d/b"}));
    }

    void wipeArguments()
    {
        QCOMPARE(peaWipeArguments(QStringLiteral("VERY_FAST"), {QStringLiteral("/d/a"), QStringLiteral("/d/b")}),
                 (QStringList{"WIPE", "VERY_FAST", "/d/a", "/d/b"}));
    }

    // Review finding: tens of thousands of paths overflow the command
    // line (2 MiB): then they go in a list file.
    void listFiles()
    {
        QCOMPARE(peaWithListFile(peaCheckArguments({QStringLiteral("/d/a")}), QStringLiteral("/t/list")),
                 (QStringList{"CHECK", "HEX", "CRC32", "CRC64", "MD5", "RIPEMD160", "SHA1", "BLAKE2S", "SHA256",
                              "SHA3_256", "ON", "FROMFILE", "/t/list"}));
        QCOMPARE(peaWithListFile(peaWipeArguments(QStringLiteral("FAST"), {QStringLiteral("/d/a")}),
                                 QStringLiteral("/t/list")),
                 (QStringList{"WIPE", "FAST", "FROMFILE", "/t/list"}));
        SevenZipAddOptions options;
        const QStringList pea = peaCreateArguments(QStringLiteral("/o/x.pea"), {QStringLiteral("/d/a")}, options);
        QCOMPARE(peaWithListFile(pea, QStringLiteral("/t/list")).mid(pea.size() - 2),
                 (QStringList{"FROMFILE", "/t/list"}));
        QVERIFY(!commandLineTooLong(QStringList(1000, QString(100, QLatin1Char('a')))));
        QVERIFY(commandLineTooLong(QStringList(20000, QString(100, QLatin1Char('a')))));
        QVERIFY(commandLineTooLong({QString(200 * 1024, QLatin1Char('a'))}));
        QCOMPARE(listFileContents({QStringLiteral("/d/a"), QStringLiteral("/d/é b")}),
                 std::optional<QByteArray>("/d/a\n/d/\xc3\xa9 b\n"));
        QCOMPARE(listFileContents({QStringLiteral("/d/a\nb")}), std::optional<QByteArray>());
    }

    void firstVolumes()
    {
        QVERIFY(isFirstRawVolume(QStringLiteral("a.iso.001")));
        QVERIFY(!isFirstRawVolume(QStringLiteral("a.iso.002")));
        QVERIFY(!isFirstRawVolume(QStringLiteral(".001")));
        QVERIFY(!isFirstRawVolume(QStringLiteral("a.iso")));
    }
};

QTEST_GUILESS_MAIN(TestPeaCommand)
#include "tst_peacommand.moc"
