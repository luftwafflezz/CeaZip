// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for launcher/ProgressParser
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "launcher/ProgressParser.h"

#include <QFile>
#include <QTest>

using namespace ceazip::launcher;

class TestProgressParser : public QObject
{
    Q_OBJECT

private slots:
    void parse_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("expected");
        QTest::newRow("empty") << "" << -1;
        QTest::newRow("no percentage") << "Scanning the drive" << -1;
        QTest::newRow("single") << "  7%" << 7;
        QTest::newRow("with file") << " 42% 3 - dir/file.txt" << 42;
        QTest::newRow("latest wins") << " 10%\b\b\b\b 55%\b\b\b\b 90% 1 - a" << 90;
        QTest::newRow("carriage return") << " 10%\r 20%" << 20;
        QTest::newRow("hundred") << "\b\b\b\b100%" << 100;
        QTest::newRow("over 100 ignored") << " 30%\b\b\b\b\b101%" << 30;
        QTest::newRow("percent in file name ignored") << " 12% 1 - 50%off.txt" << 12;
        QTest::newRow("percent only in file name") << " 1 - 50%off.txt" << -1;
        // Erased update after the latest percentage: fall back to it.
        QTest::newRow("trailing erase") << " 64%\b\b\b\b    \b\b\b\b" << 64;
    }

    void parse()
    {
        QFETCH(QString, text);
        QFETCH(int, expected);
        QCOMPARE(parseSevenZipProgress(text), expected);
    }

    void realOutput()
    {
        // stderr of "7z x -bsp2" on a small archive, captured from 7-Zip 26.
        QFile file(QStringLiteral(CEAZIP_TEST_DATA_DIR "/7z/extract-progress.stderr.bin"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(file.readAll());
        QCOMPARE(parseSevenZipProgress(text), 0);
    }

    void onlyLastWindowIsRead()
    {
        // A percentage older than the 16000-character window is not seen.
        const QString text = QStringLiteral(" 33%") + QString(16000, QLatin1Char('x'));
        QCOMPARE(parseSevenZipProgress(text), -1);
    }
};

QTEST_GUILESS_MAIN(TestProgressParser)
#include "tst_progressparser.moc"
