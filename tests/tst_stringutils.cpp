// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/StringUtils
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/StringUtils.h"

#include <QTest>

#include <limits>

using namespace ceazip::core;

class TestStringUtils : public QObject
{
    Q_OBJECT

private slots:
    void binary_data()
    {
        QTest::addColumn<quint64>("bytes");
        QTest::addColumn<QString>("expected");
        QTest::newRow("zero") << quint64(0) << "0 B";
        QTest::newRow("below 1 KB") << quint64(1023) << "1023 B";
        QTest::newRow("1 KB") << quint64(1024) << "1.0 KB";
        QTest::newRow("1.5 KB") << quint64(1536) << "1.5 KB";
        QTest::newRow("decimals truncate") << quint64(2047) << "1.9 KB";
        QTest::newRow("1 MB") << quint64(1024) * 1024 << "1.0 MB";
        QTest::newRow("3 GB") << quint64(3) * 1024 * 1024 * 1024 << "3.0 GB";
        QTest::newRow("TB is the largest unit")
            << quint64(2048) * 1024 * 1024 * 1024 * 1024 << "2048.0 TB";
        // PeaZip multiplies before dividing and overflows here.
        QTest::newRow("no overflow near 2^64")
            << std::numeric_limits<quint64>::max() << "16777215.9 TB";
    }

    void binary()
    {
        QFETCH(quint64, bytes);
        QFETCH(QString, expected);
        QCOMPARE(niceNumber(bytes), expected);
    }

    void decimal()
    {
        QCOMPARE(niceNumber(999, SizeBase::Decimal), QStringLiteral("999 B"));
        QCOMPARE(niceNumber(1500, SizeBase::Decimal), QStringLiteral("1.5 KB"));
        QCOMPARE(niceNumber(2500000, SizeBase::Decimal), QStringLiteral("2.5 MB"));
    }

    void bytesBase()
    {
        QCOMPARE(niceNumber(123456789, SizeBase::Bytes), QStringLiteral("123456789"));
    }

    void fromString()
    {
        QCOMPARE(niceNumber(QStringLiteral("1536")), QStringLiteral("1.5 KB"));
        QCOMPARE(niceNumber(QStringLiteral("")), QStringLiteral(""));
        QCOMPARE(niceNumber(QStringLiteral("n/a")), QStringLiteral("n/a"));
    }
};

QTEST_GUILESS_MAIN(TestStringUtils)
#include "tst_stringutils.moc"
