// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for upx commands (core/backends/UpxCommand)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/UpxCommand.h"

#include <QTest>

using namespace ceazip::core;

Q_DECLARE_METATYPE(ceazip::core::CompressionLevel)

class TestUpxCommand : public QObject
{
    Q_OBJECT

private slots:
    void compress()
    {
        // A copy, written beside: the program itself is kept.
        QCOMPARE(upxArguments(QStringLiteral("/h/-prog"), QStringLiteral("/o/prog - 1"),
                              CompressionLevel::Normal),
                 (QStringList{"--best", "-o", "/o/prog - 1", "--", "/h/-prog"}));
    }

    void levels_data()
    {
        QTest::addColumn<CompressionLevel>("level");
        QTest::addColumn<QStringList>("switches");
        // PeaZip's default is --best (level_upx 10).
        QTest::newRow("store") << CompressionLevel::Store << QStringList{"-1"};
        QTest::newRow("fastest") << CompressionLevel::Fastest << QStringList{"-1"};
        QTest::newRow("fast") << CompressionLevel::Fast << QStringList{"-5"};
        QTest::newRow("normal") << CompressionLevel::Normal << QStringList{"--best"};
        QTest::newRow("maximum") << CompressionLevel::Maximum << QStringList{"--brute"};
        QTest::newRow("ultra") << CompressionLevel::Ultra << QStringList{"--ultra-brute"};
    }

    void levels()
    {
        QFETCH(CompressionLevel, level);
        QFETCH(QStringList, switches);
        QCOMPARE(upxArguments(QStringLiteral("i"), QStringLiteral("o"), level).first(),
                 switches.first());
    }
};

QTEST_GUILESS_MAIN(TestUpxCommand)
#include "tst_upxcommand.moc"
